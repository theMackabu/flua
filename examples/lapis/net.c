#include <netdb.h>
#include <sys/socket.h>
#ifndef EAI_SYSTEM
#define EAI_SYSTEM (-11)
#endif
static struct hostent *gethostbyaddr(const void *addr, socklen_t len, int family) {
  h_errno = HOST_NOT_FOUND;
  return NULL;
}
static const char *hstrerror(int e) {
  return "host lookup unavailable";
}
#include "usocket.c"
