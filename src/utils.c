#include "ft_traceroute.h"
#include <stdarg.h>

/* Convert a timeval into milliseconds (floating point). */
double	tv_to_ms(struct timeval *tv)
{
  return ((double)tv->tv_sec * 1000.0 + (double)tv->tv_usec / 1000.0);
}

/* res = a - b (a is assumed >= b). */
void	tv_diff(struct timeval *a, struct timeval *b, struct timeval *res)
{
  res->tv_sec = a->tv_sec - b->tv_sec;
  res->tv_usec = a->tv_usec - b->tv_usec;
  if (res->tv_usec < 0)
  {
    res->tv_sec -= 1;
    res->tv_usec += 1000000;
  }
}

double	elapsed_ms(struct timeval *start, struct timeval *end)
{
  struct timeval	d;

  tv_diff(end, start, &d);
  return (tv_to_ms(&d));
}

void	fatal(const char *fmt, ...)
{
  va_list	ap;

  va_start(ap, fmt);
  fprintf(stderr, "ft_traceroute: ");
  vfprintf(stderr, fmt, ap);
  fprintf(stderr, "\n");
  va_end(ap);
  exit(EXIT_FAILURE);
}
