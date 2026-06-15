#include "fusion_core.h"

#include <math.h>
#include <string.h>

static float fusion_clamp_score(float value)
{
    if (!isfinite(value) || value <= 0.0f) {
        return 0.0f;
    }
    if (value >= 1.0f) {
        return 1.0f;
    }
    return value;
}

static bool fusion_sequence_is_newer(uint16_t candidate, uint16_t previous)
{
    return (int16_t)(candidate - previous) > 0;
}

void fusion_core_init(fusion_core_t *core)
{
    if (core != NULL) {
        memset(core, 0, sizeof(*core));
    }
}

bool fusion_core_push(fusion_core_t *core,
                      uint8_t node_id,
                      const sensing_feature_t *feature,
                      uint32_t received_ms)
{
    if (core == NULL || feature == NULL || node_id == 0U ||
        node_id > FUSION_NODE_COUNT) {
        return false;
    }

    fusion_node_t *node = &core->nodes[node_id - 1U];
    const uint16_t wire_sequence = (uint16_t)feature->sequence;
    const bool previously_offline =
        node->seen && received_ms - node->received_ms > FUSION_OFFLINE_AFTER_MS;
    if (node->seen && !previously_offline &&
        !fusion_sequence_is_newer(wire_sequence, node->wire_sequence)) {
        return false;
    }

    node->feature = *feature;
    node->received_ms = received_ms;
    node->wire_sequence = wire_sequence;
    node->seen = true;
    return true;
}

fusion_node_status_t fusion_core_node_status(const fusion_core_t *core,
                                             uint8_t node_id,
                                             uint32_t now_ms)
{
    if (core == NULL || node_id == 0U || node_id > FUSION_NODE_COUNT) {
        return FUSION_NODE_NEVER_SEEN;
    }

    const fusion_node_t *node = &core->nodes[node_id - 1U];
    if (!node->seen) {
        return FUSION_NODE_NEVER_SEEN;
    }

    const uint32_t age_ms = now_ms - node->received_ms;
    if (age_ms <= FUSION_STALE_AFTER_MS) {
        return FUSION_NODE_ACTIVE;
    }
    if (age_ms <= FUSION_OFFLINE_AFTER_MS) {
        return FUSION_NODE_STALE;
    }
    return FUSION_NODE_OFFLINE;
}

void fusion_core_snapshot(const fusion_core_t *core,
                          uint32_t now_ms,
                          fusion_snapshot_t *snapshot)
{
    if (core == NULL || snapshot == NULL) {
        return;
    }

    memset(snapshot, 0, sizeof(*snapshot));
    for (uint8_t node_id = 1U; node_id <= FUSION_NODE_COUNT; node_id++) {
        const fusion_node_status_t status =
            fusion_core_node_status(core, node_id, now_ms);
        if (status == FUSION_NODE_STALE) {
            snapshot->stale_nodes++;
            continue;
        }
        if (status != FUSION_NODE_ACTIVE) {
            snapshot->offline_nodes++;
            continue;
        }

        snapshot->active_nodes++;
        const sensing_feature_t *feature = &core->nodes[node_id - 1U].feature;
        const float quality = fusion_clamp_score(feature->quality_score);
        const float loss = fusion_clamp_score(feature->loss_rate);
        const float weight = quality * (1.0f - loss);
        const float motion = fusion_clamp_score(feature->motion_score);
        const float presence = fusion_clamp_score(feature->presence_score);
        const float impact = fusion_clamp_score(feature->impact_score);

        snapshot->node_motion[node_id - 1U] = motion;
        snapshot->node_presence[node_id - 1U] = presence;
        snapshot->node_impact[node_id - 1U] = impact;
        snapshot->node_weight[node_id - 1U] = weight;
        if (weight <= 0.0f) {
            continue;
        }
        snapshot->motion += weight * motion;
        snapshot->presence += weight * presence;
        snapshot->impact += weight * impact;
        snapshot->total_weight += weight;
        if (impact >= FUSION_IMPACT_THRESHOLD) {
            snapshot->impact_nodes++;
        }
    }

    if (snapshot->total_weight > 0.0f) {
        snapshot->motion /= snapshot->total_weight;
        snapshot->presence /= snapshot->total_weight;
        snapshot->impact /= snapshot->total_weight;
    }
    snapshot->degraded = snapshot->active_nodes < FUSION_NODE_COUNT;
}
