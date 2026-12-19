// SNTP and the DNS cache, both touched only in lwIP's context. Arduino's hostByName calls
// dns_clear_cache() from any task when the IP state changes: -Wl,--wrap=dns_clear_cache.
#include "sntp_dns.h"
#include <esp_netif.h>
#include <lwip/apps/sntp.h>
#include <lwip/dns.h>

extern "C" void __real_dns_clear_cache(void);

// A lookup that SNTP waits for fails here, and SNTP would start the next one from inside
// the clear, which then wipes it: the clock would never be set. Without server names it
// waits for its retry timer instead.
static esp_err_t clearCache(void*) {
  const char* name[SNTP_MAX_SERVERS];
  for (int i = 0; i < SNTP_MAX_SERVERS; i++) {
    name[i] = sntp_getservername(i);
    sntp_setservername(i, nullptr);
  }
  __real_dns_clear_cache();
  for (int i = 0; i < SNTP_MAX_SERVERS; i++) sntp_setservername(i, name[i]);
  return ESP_OK;
}

extern "C" void __wrap_dns_clear_cache(void) { esp_netif_tcpip_exec(clearCache, nullptr); }

static esp_err_t startSntp(void* ctx) {
  const char* const* server = (const char* const*)ctx;
  if (sntp_enabled()) sntp_stop();
  sntp_setoperatingmode(SNTP_OPMODE_POLL);
  for (int i = 0; i < SNTP_MAX_SERVERS; i++) sntp_setservername(i, i < 2 ? server[i] : nullptr);
  sntp_init();
  return ESP_OK;
}

void sntpStart(const char* server1, const char* server2) {
  const char* server[2] = {server1, server2};
  esp_netif_tcpip_exec(startSntp, server);
}
