#include "ft_traceroute.h"

/* Per-probe state through its lifetime. */
# define P_UNSENT    0
# define P_INFLIGHT  1
# define P_DONE      2
# define P_LOST      3

typedef struct s_probe
{
  int			ttl;      /* TTL this probe was sent with              */
  int			dport;    /* destination port, unique per probe        */
  double	sent_ms;  /* send time, ms since the run started       */
  int			state;    /* P_UNSENT / P_INFLIGHT / P_DONE / P_LOST   */
  double	rtt;      /* round-trip time in ms (when P_DONE)       */
  int			code;     /* ICMP unreachable code (-1 if not one)     */
  struct sockaddr_in	from; /* who answered                      */
}	t_probe;

/* Loop cursor shared by the send/receive helpers. */
typedef struct s_ctx
{
  int		next;          /* index of the next probe to send         */
  int		reached;       /* TTL that hit the destination (0 = none) */
  int		max_replied;   /* highest TTL that produced any reply     */
  double	last_reply_ms; /* time of the most recent reply         */
}	t_ctx;

/*
 * Two sockets, exactly like the reference: a UDP socket to *send* the probes
 * (its TTL is bumped hop by hop with IP_TTL) and a raw ICMP socket to *receive*
 * the "time exceeded" / "port unreachable" answers the routers send back.
 */
static int	open_send_socket(t_trace *tr)
{
  struct sockaddr_in	src;
  int			fd;

  fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (fd < 0)
  {
    fprintf(stderr, "ft_traceroute: socket: %s\n", strerror(errno));
    return (-1);
  }
  if (tr->opt.tos > 0)
    setsockopt(fd, IPPROTO_IP, IP_TOS, &tr->opt.tos, sizeof(tr->opt.tos));
  if (tr->opt.device)
    setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, tr->opt.device,
      strlen(tr->opt.device) + 1);
  /* bind our source port (and optional -s source address) so we can later
   * recognise our own datagram quoted back inside the ICMP errors. */
  memset(&src, 0, sizeof(src));
  src.sin_family = AF_INET;
  src.sin_port = htons(tr->sport);
  src.sin_addr.s_addr = INADDR_ANY;
  if (tr->opt.source && inet_pton(AF_INET, tr->opt.source, &src.sin_addr) != 1)
  {
    fprintf(stderr, "ft_traceroute: bad source address %s\n", tr->opt.source);
    close(fd);
    return (-1);
  }
  if (bind(fd, (struct sockaddr *)&src, sizeof(src)) < 0)
  {
    fprintf(stderr, "ft_traceroute: bind: %s\n", strerror(errno));
    close(fd);
    return (-1);
  }
  return (fd);
}

static int	open_recv_socket(void)
{
  int	fd;

  fd = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
  if (fd < 0)
  {
    if (errno == EPERM || errno == EACCES)
      fprintf(stderr, "ft_traceroute: raw socket requires privileges "
        "(run as root).\n");
    else
      fprintf(stderr, "ft_traceroute: socket: %s\n", strerror(errno));
    return (-1);
  }
  return (fd);
}
static double	now_ms(struct timeval *t0)
{
  struct timeval	now;

  gettimeofday(&now, NULL);
  return (elapsed_ms(t0, &now));
}

/*
 * If buf holds a time-exceeded / unreachable ICMP message that quotes one of
 * *our* UDP probes (its source port matches ours), return the quoted
 * destination port -- which identifies the exact probe -- and hand back the
 * ICMP header through *out. Otherwise return -1.
 */
static int	parse_reply(uint8_t *buf, ssize_t n, uint16_t sport,
  struct icmphdr **out)
{
  struct iphdr	*ip;
  struct icmphdr	*icmp;
  struct iphdr	*inner;
  uint16_t		*ports;
  size_t			hlen;

  ip = (struct iphdr *)buf;
  hlen = ip->ihl * 4;
  if (n < (ssize_t)(hlen + sizeof(struct icmphdr)))
    return (-1);
  icmp = (struct icmphdr *)(buf + hlen);
  if (icmp->type != ICMP_TIME_EXCEEDED && icmp->type != ICMP_DEST_UNREACH)
    return (-1);
  inner = (struct iphdr *)(buf + hlen + sizeof(struct icmphdr));
  if (n < (ssize_t)(hlen + sizeof(struct icmphdr) + inner->ihl * 4 + 8))
    return (-1);
  if (inner->protocol != IPPROTO_UDP)
    return (-1);
  ports = (uint16_t *)((uint8_t *)inner + inner->ihl * 4);
  if (ntohs(ports[0]) != sport)
    return (-1);
  *out = icmp;
  return (ntohs(ports[1]));
}

static int	inflight(t_probe *pr, int total)
{
  int	i;
  int	c;

  c = 0;
  i = 0;
  while (i < total)
    c += (pr[i++].state == P_INFLIGHT);
  return (c);
}

/*
 * Keep up to SIM_PROBES probes in flight. Probes are laid out in TTL order, so
 * once the destination is reached we stop as soon as we meet a farther TTL.
 */
static void	fill_window(t_trace *tr, t_probe *pr, int total, t_ctx *ctx)
{
  uint8_t	payload[DEFAULT_DATALEN];

  memset(payload, 0, sizeof(payload));
  while (inflight(pr, total) < SIM_PROBES && ctx->next < total)
  {
    if (ctx->reached && pr[ctx->next].ttl > ctx->reached)
      break ;
    setsockopt(tr->send_fd, IPPROTO_IP, IP_TTL, &pr[ctx->next].ttl,
      sizeof(int));
    tr->dest.sin_port = htons(pr[ctx->next].dport);
    pr[ctx->next].sent_ms = now_ms(&tr->t0);
    sendto(tr->send_fd, payload, tr->opt.datalen, 0,
      (struct sockaddr *)&tr->dest, sizeof(tr->dest));
    pr[ctx->next].state = P_INFLIGHT;
    ctx->next++;
  }
}

/*
 * A probe is written off when it exceeds PROBE_TIMEOUT, when it sits at or
 * before a TTL that has already answered (a router that near would have replied
 * by now), or when it lies beyond a destination we have already reached.
 */
static void	expire_probes(t_probe *pr, int total, t_ctx *ctx, double nowm)
{
  int	i;

  i = 0;
  while (i < total)
  {
    if (pr[i].state == P_INFLIGHT)
    {
      if (nowm >= pr[i].sent_ms + PROBE_TIMEOUT * 1000.0)
        pr[i].state = P_LOST;
      else if (ctx->reached && pr[i].ttl > ctx->reached)
        pr[i].state = P_LOST;
      else if (ctx->max_replied && pr[i].ttl <= ctx->max_replied
        && nowm >= ctx->last_reply_ms + GRACE_MS)
        pr[i].state = P_LOST;
    }
    i++;
  }
}

/* Milliseconds until the next probe is due to expire (drives select's wait). */
static double	next_timeout(t_probe *pr, int total, t_ctx *ctx, double nowm)
{
  double	ev;
  double	cand;
  int		i;

  ev = nowm + PROBE_TIMEOUT * 1000.0;
  i = 0;
  while (i < total)
  {
    if (pr[i].state == P_INFLIGHT)
    {
      cand = pr[i].sent_ms + PROBE_TIMEOUT * 1000.0;
      if (ctx->max_replied && pr[i].ttl <= ctx->max_replied
        && ctx->last_reply_ms + GRACE_MS < cand)
        cand = ctx->last_reply_ms + GRACE_MS;
      if (cand < ev)
        ev = cand;
    }
    i++;
  }
  if (ev - nowm < 0.0)
    return (0.0);
  return (ev - nowm);
}

/* Read one ICMP reply and fold it into the matching probe. */
static void	handle_reply(t_trace *tr, t_probe *pr, int total, t_ctx *ctx)
{
  uint8_t		buf[RECV_BUFLEN];
  struct sockaddr_in	from;
  struct icmphdr	*icmp;
  socklen_t		fromlen;
  ssize_t		n;
  int			idx;

  fromlen = sizeof(from);
  n = recvfrom(tr->recv_fd, buf, sizeof(buf), 0,
      (struct sockaddr *)&from, &fromlen);
  if (n <= 0)
    return ;
  idx = parse_reply(buf, n, tr->sport, &icmp);
  idx -= tr->opt.base_port; /* This is the trick to get the index in the prob! */
  if (idx < 0 || idx >= total || pr[idx].state != P_INFLIGHT)
    return ;
  pr[idx].state = P_DONE;
  pr[idx].from = from;
  pr[idx].rtt = now_ms(&tr->t0) - pr[idx].sent_ms;
  pr[idx].code = (icmp->type == ICMP_DEST_UNREACH) ? icmp->code : -1;
  ctx->last_reply_ms = now_ms(&tr->t0);
  if (pr[idx].ttl > ctx->max_replied)
    ctx->max_replied = pr[idx].ttl;
  if (from.sin_addr.s_addr == tr->dest.sin_addr.s_addr
    && (!ctx->reached || pr[idx].ttl < ctx->reached))
    ctx->reached = pr[idx].ttl;
}

/*
 * traceroute annotates a terminal "unreachable" reply with a short code:
 *   !H host, !N net, !P protocol, !F frag needed, !S source route, !X admin.
 * A port-unreachable (code 3) is the normal "arrived" signal and prints
 * nothing.
 */
static const char	*unreach_flag(int code)
{
  if (code == ICMP_HOST_UNREACH)
    return (" !H");
  if (code == ICMP_NET_UNREACH)
    return (" !N");
  if (code == ICMP_PROT_UNREACH)
    return (" !P");
  if (code == ICMP_FRAG_NEEDED)
    return (" !F");
  if (code == ICMP_SR_FAILED)
    return (" !S");
  if (code == ICMP_PKT_FILTERED)
    return (" !X");
  return ("");
}

/*
 * One probe result on the current hop line. traceroute reprints the address
 * only when it differs from the previous probe on the same line; a probe with
 * no answer shows a lone "*". *last holds the address last printed.
 */
static void	print_probe(t_probe *p, char *last)
{
  char	*addr;

  if (p->state != P_DONE)
  {
    printf(" *");
    return ;
  }
  addr = inet_ntoa(p->from.sin_addr);
  if (strcmp(last, addr) != 0)
  {
    printf(" %s", addr);
    strncpy(last, addr, INET_ADDRSTRLEN - 1);
    last[INET_ADDRSTRLEN - 1] = '\0';
  }
  printf("  %.3f ms", p->rtt);
  if (p->code >= 0 && p->code != ICMP_PORT_UNREACH)
    printf("%s", unreach_flag(p->code));
}

/* Print one hop line for the given TTL. */
static void	print_hop(t_trace *tr, t_probe *pr, int ttl)
{
  char	last[INET_ADDRSTRLEN];
  int	base;
  int	p;

  printf("%2d ", ttl);
  last[0] = '\0';
  base = (ttl - tr->opt.first_ttl) * tr->opt.nprobes;
  p = 0;
  while (p < tr->opt.nprobes)
  {
    print_probe(&pr[base + p], last);
    p++;
  }
  printf("\n");
}

/* A hop is printable once every one of its probes has a final answer. */
static int	hop_ready(t_trace *tr, t_probe *pr, int total, int ttl)
{
  int	base;
  int	p;

  base = (ttl - tr->opt.first_ttl) * tr->opt.nprobes;
  p = 0;
  while (p < tr->opt.nprobes)
  {
    if (base + p >= total)
      return (0);
    if (pr[base + p].state == P_UNSENT || pr[base + p].state == P_INFLIGHT)
      return (0);
    p++;
  }
  return (1);
}

/*
 * Drive the whole trace: send probes in a sliding window, gather replies, and
 * print each hop line the moment that hop is fully resolved -- so lines stream
 * out in TTL order as the trace advances, exactly like the reference. Returns
 * the TTL that reached the destination, or 0 if it was never reached.
 */
static int	stream_loop(t_trace *tr, t_probe *pr, int total)
{
  t_ctx		ctx;
  fd_set	rfds;
  struct timeval	tv;
  double	timeout;
  int		printed;

  memset(&ctx, 0, sizeof(ctx));
  printed = tr->opt.first_ttl;
  while (42)
  {
    fill_window(tr, pr, total, &ctx);
    expire_probes(pr, total, &ctx, now_ms(&tr->t0));
    while (hop_ready(tr, pr, total, printed))
    {
      print_hop(tr, pr, printed);
      if (ctx.reached && printed == ctx.reached)
        return (ctx.reached);
      if (++printed > tr->opt.max_hops)
        return (ctx.reached);
    }
    if (inflight(pr, total) == 0 && ctx.next >= total)
      return (ctx.reached);
    timeout = next_timeout(pr, total, &ctx, now_ms(&tr->t0));
    tv.tv_sec = (time_t)(timeout / 1000.0);
    tv.tv_usec = (suseconds_t)((timeout - tv.tv_sec * 1000.0) * 1000.0);
    FD_ZERO(&rfds);
    FD_SET(tr->recv_fd, &rfds);
    if (select(tr->recv_fd + 1, &rfds, NULL, NULL, &tv) > 0)
      handle_reply(tr, pr, total, &ctx);
  }
}

/* Build the probe table (TTL order, one distinct port each) up front. */
static void	init_probes(t_trace *tr, t_probe *pr, int total)
{
  int	i;

  i = 0;
  while (i < total)
  {
    pr[i].ttl = tr->opt.first_ttl + i / tr->opt.nprobes;
    pr[i].dport = tr->opt.base_port + i;
    pr[i].state = P_UNSENT;
    pr[i].code = -1;
    i++;
  }
}

int	run_traceroute(t_trace *tr)
{
  t_probe	*probes;
  int		total;

  tr->send_fd = open_send_socket(tr);
  if (tr->send_fd < 0)
    return (EXIT_FAILURE);
  tr->recv_fd = open_recv_socket();
  if (tr->recv_fd < 0)
    return (close(tr->send_fd), EXIT_FAILURE);
  total = (tr->opt.max_hops - tr->opt.first_ttl + 1) * tr->opt.nprobes;
  probes = malloc(sizeof(*probes) * total);
  if (!probes)
    return (close(tr->send_fd), close(tr->recv_fd), EXIT_FAILURE);
  init_probes(tr, probes, total);
  printf("traceroute to %s (%s), %d hops max, %zu byte packets\n",
    tr->host, tr->dest_str, tr->opt.max_hops,
    IP_UDP_HDRLEN + tr->opt.datalen);
  gettimeofday(&tr->t0, NULL);
  stream_loop(tr, probes, total);
  free(probes);
  close(tr->send_fd);
  close(tr->recv_fd);
  return (EXIT_SUCCESS);
}
