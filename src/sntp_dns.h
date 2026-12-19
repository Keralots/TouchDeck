#ifndef SNTP_DNS_H
#define SNTP_DNS_H

// configTzTime() without the time zone, in lwIP's context on every chip. The names are
// kept by pointer: string literals only.
void sntpStart(const char* server1, const char* server2);

#endif  // SNTP_DNS_H
