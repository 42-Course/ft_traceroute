#include "ft_traceroute.h"
#include <limits.h>

void	print_usage(FILE *stream)
{
  fprintf(stream,
    "Usage: ft_traceroute [-i device] [-m max_ttl] [-p port] [-s src_addr]\n"
    "                     [-t tos] [--help] host\n");
}

void	print_help(void)
{
  printf("Usage: ft_traceroute [OPTION...] HOST\n");
  printf("Print the route packets trace to network host.\n\n");
  printf("  -i device                  bind to this network interface\n");
  printf("  -m max_ttl                 max number of hops (default 30)\n");
  printf("  -p port                    base destination port "
    "(default 33434)\n");
  printf("  -s src_addr                use this source address\n");
  printf("  -t tos                     set the IP type of service\n");
  printf("      --help                 give this help list\n\n");
  printf("Report bugs to <bug-ft_traceroute@42.fr>.\n");
}

static long	parse_long(const char *str, const char *name, long min, long max)
{
  char	*end;
  long	value;

  if (!str)
    fatal("option '-%s' requires an argument", name);
  errno = 0;
  value = strtol(str, &end, 10);
  if (end == str || *end != '\0')
    fatal("invalid value ('%s') for '-%s'", str, name);
  if (errno == ERANGE || value < min || value > max)
    fatal("value out of range ('%s') for '-%s'", str, name);
  return (value);
}

/* Options -m -p -t take a number; -i -s take a string. */
static int	needs_value(char c)
{
  return (c == 'i' || c == 'm' || c == 'p' || c == 's' || c == 't');
}

static void	apply_value(t_trace *tr, char c, char *v)
{
  if (c == 'm')
    tr->opt.max_hops = parse_long(v, "m", 1, 255);
  else if (c == 'p')
    tr->opt.base_port = parse_long(v, "p", 1, 65535);
  else if (c == 't')
    tr->opt.tos = parse_long(v, "t", 0, 255);
  else if (c == 'i')
    tr->opt.device = v;
  else if (c == 's')
    tr->opt.source = v;
}

/*
 * Handle a "-x" token. Returns 1 when the following argv element was consumed
 * as the option's value, 0 otherwise. A value may be attached ("-m30") or come
 * as the next argument ("-m 30").
 */
static int	handle_short(char *token, char *next, t_trace *tr)
{
  char	c;

  c = token[1];
  if (!needs_value(c))
  {
    fprintf(stderr, "ft_traceroute: invalid option -- '%c'\n", c);
    print_usage(stderr);
    exit(EXIT_FAILURE);
  }
  if (token[2])
  {
    apply_value(tr, c, &token[2]);
    return (0);
  }
  if (!next)
    fatal("option requires an argument -- '%c'", c);
  apply_value(tr, c, next);
  return (1);
}

static void	init_defaults(t_trace *tr)
{
  memset(tr, 0, sizeof(*tr));
  tr->opt.max_hops = DEFAULT_MAX_HOPS;
  tr->opt.first_ttl = DEFAULT_FIRST_TTL;
  tr->opt.nprobes = DEFAULT_NPROBES;
  tr->opt.base_port = DEFAULT_BASE_PORT;
  tr->opt.datalen = DEFAULT_DATALEN;
  tr->sport = (uint16_t)((getpid() & 0xffff) | 0x8000);
}

int	parse_args(int argc, char **argv, t_trace *tr, char **target)
{
  int	i;

  init_defaults(tr);
  *target = NULL;
  i = 1;
  while (i < argc)
  {
    if (!strcmp(argv[i], "--help"))
    {
      print_help();
      exit(EXIT_SUCCESS);
    }
    else if (argv[i][0] == '-' && argv[i][1] != '\0')
      i += handle_short(argv[i], (i + 1 < argc) ? argv[i + 1] : NULL, tr);
    else if (!*target)
      *target = argv[i];
    i++;
  }
  if (!*target)
  {
    fprintf(stderr, "ft_traceroute: missing host operand\n");
    print_usage(stderr);
    return (-1);
  }
  return (0);
}
