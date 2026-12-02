#ifndef DEVICE_METRICS_H
#define DEVICE_METRICS_H

#include "pc_metrics.h"

// The deck's own readings as a metric source: a metric tile with "pc": "@deck".
#define DEVICE_PC_ID "@deck"

enum : uint8_t {
  DEV_CPU = 1,   // %, both cores
  DEV_CPU0,      // %
  DEV_CPU1,      // %
  DEV_RAM,       // % of the internal heap in use
  DEV_PSRAM,     // % of the PSRAM heap in use
  DEV_UPTIME,    // s
  DEV_WIFI,      // RSSI in dBm
  DEV_COUNT = DEV_WIFI
};

// Take one sample a second (call from the loop).
void deviceMetricsTick();
// Bumps on every sample.
uint32_t deviceMetricsVersion();
// The source with the latest sample and the chart history; null until the first sample.
const PcSource* deviceSource();

#endif  // DEVICE_METRICS_H
