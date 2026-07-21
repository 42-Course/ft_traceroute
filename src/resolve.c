#include "ft_traceroute.h"

/*
 * Forward-resolve the target into tr->dest (IPv4 only). The subject requires
 * that the per-hop display never runs DNS, so we resolve the *destination*
 * once here for the header line and print bare numeric addresses for the hops.
 *
 * tr->host keeps the string exactly as typed by the user (what the header line
 * shows before the parenthesised address), and tr->dest_str holds the dotted
 * quad produced with inet_ntoa.
 */
int	resolve_host(t_trace *tr, const char *target)
{
  struct addrinfo	hints;
  struct addrinfo	*res;
  int				rc;

  memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_DGRAM;
  hints.ai_protocol = IPPROTO_UDP;
  rc = getaddrinfo(target, NULL, &hints, &res);
  if (rc != 0)
  {
    fprintf(stderr, "ft_traceroute: %s: %s\n", target, gai_strerror(rc));
    return (-1);
  }
  tr->dest = *(struct sockaddr_in *)res->ai_addr;
  tr->dest.sin_family = AF_INET;
  strncpy(tr->dest_str, inet_ntoa(tr->dest.sin_addr), INET_ADDRSTRLEN - 1);
  tr->dest_str[INET_ADDRSTRLEN - 1] = '\0';
  tr->host = (char *)target;
  freeaddrinfo(res);
  return (0);
}
