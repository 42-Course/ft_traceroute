#ifndef FT_TRACEROUTE_H
# define FT_TRACEROUTE_H

# include <stdio.h>
# include <stdlib.h>
# include <string.h>
# include <unistd.h>
# include <errno.h>
# include <stdbool.h>
# include <stdint.h>
# include <netdb.h>
# include <sys/time.h>
# include <sys/socket.h>
# include <sys/types.h>
# include <arpa/inet.h>
# include <netinet/in.h>
# include <netinet/ip.h>
# include <netinet/ip_icmp.h>
# include <netinet/udp.h>

# define FT_TRACEROUTE_VERSION "ft_traceroute 1.0"

/* Defaults, matching the real traceroute(8) reference. */
# define DEFAULT_MAX_HOPS   30     /* -m : last TTL we probe              */
# define DEFAULT_FIRST_TTL  1      /* first TTL we probe                  */
# define DEFAULT_NPROBES    3      /* probes sent per hop                 */
# define DEFAULT_BASE_PORT  33434  /* -p : first UDP destination port     */
# define DEFAULT_DATALEN    32     /* UDP payload; 20 + 8 + 32 = 60 bytes */
# define PROBE_TIMEOUT      3.0    /* max seconds to wait for one reply   */
# define SIM_PROBES         16     /* probes kept in flight at once       */
/* Once a farther hop has answered, a still-silent nearer probe is presumed
 * lost this many ms after the most recent reply (mirrors traceroute, which
 * would have heard a closer router by then). Keeps dead hops from stalling. */
# define GRACE_MS           200.0

/* Bytes ahead of the payload: IPv4 header (20) + UDP header (8). */
# define IP_UDP_HDRLEN      (sizeof(struct iphdr) + sizeof(struct udphdr))
/* Largest reply we ever read: outer IP + ICMP + a full quoted datagram. */
# define RECV_BUFLEN        512

typedef struct s_options
{
  int		max_hops;    /* -m  maximum TTL                            */
  int		first_ttl;   /*     starting TTL                           */
  int		nprobes;     /*     probes per hop                         */
  int		base_port;   /* -p  first destination port                 */
  size_t	datalen;   /*     UDP payload size                       */
  int		tos;         /* -t  IP type of service                     */
  char		*source;   /* -s  source address to bind to (or NULL)    */
  char		*device;   /* -i  interface to bind to (or NULL)         */
}	t_options;

typedef struct s_trace
{
  t_options	opt;
  int		send_fd;   /* UDP socket used to emit probes               */
  int		recv_fd;   /* raw ICMP socket used to catch the replies    */
  uint16_t	sport;     /* our source port, identifies our probes       */
  struct timeval	t0;    /* run start, reference for probe timestamps  */
  char		*host;     /* target as typed on the command line          */
  struct sockaddr_in	dest;              /* destination address       */
  char		dest_str[INET_ADDRSTRLEN]; /* destination, dotted-quad   */
}	t_trace;

int		parse_args(int argc, char **argv, t_trace *tr, char **target);
void	print_help(void);
void	print_usage(FILE *stream);

int		resolve_host(t_trace *tr, const char *target);

int		run_traceroute(t_trace *tr);

double	tv_to_ms(struct timeval *tv);
double	elapsed_ms(struct timeval *start, struct timeval *end);
void	tv_diff(struct timeval *a, struct timeval *b, struct timeval *res);
void	fatal(const char *fmt, ...);

#endif
