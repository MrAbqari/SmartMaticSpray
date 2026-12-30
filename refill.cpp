#include "refill.h"
#include "storage.h"

// =============================================================================
// Public Methods
// =============================================================================

void RefillMonitor::onSpray() {
    RefillData& r = StorageManager::getRefill();
    r.sprayCount++;
    StorageManager::saveRefill();
}

int RefillMonitor::getPercent() {
    const RefillData& r = StorageManager::getRefill();
    if (r.maxSprays == 0) return 0;

    int remaining = (int)r.maxSprays - (int)r.sprayCount;
    if (remaining < 0) remaining = 0;

    return (int)((float)remaining / r.maxSprays * 100.0f);
}

int RefillMonitor::getRemainingCount() {
    const RefillData& r = StorageManager::getRefill();
    int remaining = (int)r.maxSprays - (int)r.sprayCount;
    return max(0, remaining);
}

void RefillMonitor::reset(int capacityMl) {
    RefillData& r = StorageManager::getRefill();

    // Validasi kapasitas
    if (capacityMl != REFILL_ML_LARGE && capacityMl != REFILL_ML_SMALL) {
        capacityMl = REFILL_ML_LARGE;  // Fallback ke default
    }

    r.capacityMl = (uint16_t)capacityMl;
    r.maxSprays  = mlToMaxSprays(capacityMl);
    r.sprayCount = 0;

    StorageManager::saveRefill();
    Serial.printf("[Refill] Reset: %dml, max %d semprot\n", capacityMl, r.maxSprays);
}

bool RefillMonitor::isLow() {
    return getPercent() < REFILL_LOW_THRESHOLD;
}

// =============================================================================
// Private Methods
// =============================================================================

uint16_t RefillMonitor::mlToMaxSprays(int ml) {
    // Asumsi REFILL_ML_PER_SPRAY ml per semprot
    return (uint16_t)((float)ml / REFILL_ML_PER_SPRAY);
}
