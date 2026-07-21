#include "ft_traceroute.h"

int	main(int argc, char **argv)
{
  t_trace	tr;
  char		*target;
  int		ret;

  /* line-buffered stdout so each hop line lands as a unit */
  setvbuf(stdout, NULL, _IOLBF, 0);
  if (parse_args(argc, argv, &tr, &target) < 0)
    return (EXIT_FAILURE);
  if (resolve_host(&tr, target) < 0)
    return (EXIT_FAILURE);
  ret = run_traceroute(&tr);
  return (ret);
}
