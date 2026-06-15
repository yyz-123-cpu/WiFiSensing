#ifndef FUSION_CORE_H
#define FUSION_CORE_H

#include "sensing_core.h"

#include <stdbool.h>
#include <stdint.h>

#define FUSION_NODE_COUNT 3U
#define FUSION_STALE_AFTER_MS UINT32_C(500)
#define FUSION_OFFLINE_AFTER_MS UINT32_C(3000)
#define FUSION_IMPACT_THRESHOLD 0.40f

typedef enum {
    FUSION_NODE_NEVER_SEEN = 0,
    FUSION_NODE_ACTIVE,
    FUSION_NODE_STALE,
    FUSION_NODE_OFFLINE
} fusion_node_status_t;

typedef struct {
    sensing_feature_t feature;
    uint32_t received_ms;
    uint16_t wire_sequence;
    bool seen;
} fusion_node_t;

typedef struct {
    fusion_node_t nodes[FUSION_NODE_COUNT];
} fusion_core_t;

typedef struct {
    float motion;
    float presence;
    float impact;
    float node_motion[FUSION_NODE_COUNT];
    float node_presence[FUSION_NODE_COUNT];
    float node_impact[FUSION_NODE_COUNT];
    float node_weight[FUSION_NODE_COUNT];
    float total_weight;
    uint8_t active_nodes;
    uint8_t stale_nodes;
    uint8_t offline_nodes;
    uint8_t impact_nodes;
    bool degraded;
} fusion_snapshot_t;

void fusion_core_init(fusion_core_t *core);
bool fusion_core_push(fusion_core_t *core,
                      uint8_t node_id,
                      const sensing_feature_t *feature,
                      uint32_t received_ms);
fusion_node_status_t fusion_core_node_status(const fusion_core_t *core,
                                             uint8_t node_id,
                                             uint32_t now_ms);
void fusion_core_snapshot(const fusion_core_t *core,
                          uint32_t now_ms,
                          fusion_snapshot_t *snapshot);

#endif
