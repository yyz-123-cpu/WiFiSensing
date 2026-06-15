#include "fusion_core.h"
#include "test_common.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

static sensing_feature_t test_feature(uint32_t sequence,
                                      float quality,
                                      float loss,
                                      float motion,
                                      float presence,
                                      float impact)
{
    sensing_feature_t feature = {0};

    feature.sequence = sequence;
    feature.quality_score = quality;
    feature.loss_rate = loss;
    feature.motion_score = motion;
    feature.presence_score = presence;
    feature.impact_score = impact;
    return feature;
}

static void test_init_and_invalid_arguments_are_safe(void)
{
    fusion_core_t core;
    fusion_snapshot_t snapshot;
    sensing_feature_t feature = test_feature(1, 1.0f, 0.0f, 0.2f, 0.3f, 0.4f);

    memset(&core, 0xa5, sizeof(core));
    fusion_core_init(&core);
    fusion_core_snapshot(&core, 0, &snapshot);

    TEST_ASSERT_EQUAL_INT(0, snapshot.active_nodes);
    TEST_ASSERT_EQUAL_INT(0, snapshot.stale_nodes);
    TEST_ASSERT_EQUAL_INT(FUSION_NODE_COUNT, snapshot.offline_nodes);
    TEST_ASSERT_TRUE(snapshot.degraded);
    TEST_ASSERT_FALSE(fusion_core_push(NULL, 1, &feature, 0));
    TEST_ASSERT_FALSE(fusion_core_push(&core, 1, NULL, 0));
    TEST_ASSERT_FALSE(fusion_core_push(&core, 0, &feature, 0));
    TEST_ASSERT_FALSE(fusion_core_push(&core, FUSION_NODE_COUNT + 1U, &feature, 0));
    TEST_ASSERT_EQUAL_INT(FUSION_NODE_NEVER_SEEN,
                          fusion_core_node_status(NULL, 1, 0));
    TEST_ASSERT_EQUAL_INT(FUSION_NODE_NEVER_SEEN,
                          fusion_core_node_status(&core, 0, 0));
    fusion_core_init(NULL);
    fusion_core_snapshot(NULL, 0, &snapshot);
    fusion_core_snapshot(&core, 0, NULL);
}

static void test_freshness_boundaries_use_coordinator_receive_time(void)
{
    fusion_core_t core;
    sensing_feature_t feature = test_feature(1, 1.0f, 0.0f, 0.2f, 0.3f, 0.4f);

    fusion_core_init(&core);
    TEST_ASSERT_TRUE(fusion_core_push(&core, 1, &feature, 1000));

    TEST_ASSERT_EQUAL_INT(FUSION_NODE_ACTIVE,
                          fusion_core_node_status(&core, 1, 1500));
    TEST_ASSERT_EQUAL_INT(FUSION_NODE_STALE,
                          fusion_core_node_status(&core, 1, 1501));
    TEST_ASSERT_EQUAL_INT(FUSION_NODE_STALE,
                          fusion_core_node_status(&core, 1, 4000));
    TEST_ASSERT_EQUAL_INT(FUSION_NODE_OFFLINE,
                          fusion_core_node_status(&core, 1, 4001));
}

static void test_rejects_duplicate_and_out_of_order_sequences_but_accepts_wrap(void)
{
    fusion_core_t core;
    fusion_snapshot_t snapshot;
    sensing_feature_t feature = test_feature(65535, 1.0f, 0.0f, 0.1f, 0.2f, 0.3f);

    fusion_core_init(&core);
    TEST_ASSERT_TRUE(fusion_core_push(&core, 1, &feature, 100));
    TEST_ASSERT_FALSE(fusion_core_push(&core, 1, &feature, 200));

    feature.sequence = 65534;
    TEST_ASSERT_FALSE(fusion_core_push(&core, 1, &feature, 300));

    feature.sequence = 0;
    feature.motion_score = 0.9f;
    TEST_ASSERT_TRUE(fusion_core_push(&core, 1, &feature, 400));

    fusion_core_snapshot(&core, 400, &snapshot);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.9f, snapshot.motion);
}

static void test_weighted_aggregate_and_impact_consensus(void)
{
    fusion_core_t core;
    fusion_snapshot_t snapshot;
    sensing_feature_t node1 = test_feature(1, 1.0f, 0.0f, 0.2f, 0.8f, 0.4f);
    sensing_feature_t node2 = test_feature(1, 0.5f, 0.0f, 0.8f, 0.2f, 0.7f);
    sensing_feature_t node3 = test_feature(1, 1.0f, 0.5f, 0.5f, 0.5f, 0.1f);

    fusion_core_init(&core);
    TEST_ASSERT_TRUE(fusion_core_push(&core, 1, &node1, 100));
    TEST_ASSERT_TRUE(fusion_core_push(&core, 2, &node2, 100));
    TEST_ASSERT_TRUE(fusion_core_push(&core, 3, &node3, 100));

    fusion_core_snapshot(&core, 100, &snapshot);
    TEST_ASSERT_EQUAL_INT(3, snapshot.active_nodes);
    TEST_ASSERT_EQUAL_INT(0, snapshot.stale_nodes);
    TEST_ASSERT_EQUAL_INT(0, snapshot.offline_nodes);
    TEST_ASSERT_EQUAL_INT(2, snapshot.impact_nodes);
    TEST_ASSERT_FALSE(snapshot.degraded);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 2.0f, snapshot.total_weight);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.425f, snapshot.motion);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.575f, snapshot.presence);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.4f, snapshot.impact);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.2f, snapshot.node_motion[0]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.8f, snapshot.node_motion[1]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.5f, snapshot.node_motion[2]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.8f, snapshot.node_presence[0]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.2f, snapshot.node_presence[1]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.5f, snapshot.node_presence[2]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1.0f, snapshot.node_weight[0]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.5f, snapshot.node_weight[1]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.5f, snapshot.node_weight[2]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.4f, snapshot.node_impact[0]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.7f, snapshot.node_impact[1]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.1f, snapshot.node_impact[2]);
}

static void test_stale_zero_weight_and_non_finite_inputs_do_not_contribute(void)
{
    fusion_core_t core;
    fusion_snapshot_t snapshot;
    sensing_feature_t active = test_feature(1, 1.0f, 0.0f, 0.25f, 0.75f, 0.5f);
    sensing_feature_t stale = test_feature(1, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f);
    sensing_feature_t zero_weight = test_feature(1, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f);
    sensing_feature_t non_finite = test_feature(2, NAN, 0.0f, NAN, INFINITY, NAN);

    fusion_core_init(&core);
    TEST_ASSERT_TRUE(fusion_core_push(&core, 1, &active, 1000));
    TEST_ASSERT_TRUE(fusion_core_push(&core, 2, &stale, 499));
    TEST_ASSERT_TRUE(fusion_core_push(&core, 3, &zero_weight, 1000));

    fusion_core_snapshot(&core, 1000, &snapshot);
    TEST_ASSERT_EQUAL_INT(2, snapshot.active_nodes);
    TEST_ASSERT_EQUAL_INT(1, snapshot.stale_nodes);
    TEST_ASSERT_EQUAL_INT(0, snapshot.offline_nodes);
    TEST_ASSERT_EQUAL_INT(1, snapshot.impact_nodes);
    TEST_ASSERT_TRUE(snapshot.degraded);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1.0f, snapshot.total_weight);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.25f, snapshot.motion);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.75f, snapshot.presence);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.5f, snapshot.impact);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.25f, snapshot.node_motion[0]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, snapshot.node_motion[1]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1.0f, snapshot.node_motion[2]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.75f, snapshot.node_presence[0]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, snapshot.node_presence[1]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1.0f, snapshot.node_presence[2]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1.0f, snapshot.node_weight[0]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, snapshot.node_weight[1]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, snapshot.node_weight[2]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.5f, snapshot.node_impact[0]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, snapshot.node_impact[1]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1.0f, snapshot.node_impact[2]);

    TEST_ASSERT_TRUE(fusion_core_push(&core, 3, &non_finite, 1100));
    fusion_core_snapshot(&core, 1100, &snapshot);
    TEST_ASSERT_TRUE(isfinite(snapshot.motion));
    TEST_ASSERT_TRUE(isfinite(snapshot.presence));
    TEST_ASSERT_TRUE(isfinite(snapshot.impact));
}

static void test_time_wrap_uses_unsigned_age(void)
{
    fusion_core_t core;
    sensing_feature_t feature = test_feature(1, 1.0f, 0.0f, 0.2f, 0.3f, 0.4f);
    const uint32_t received = UINT32_MAX - UINT32_C(100);

    fusion_core_init(&core);
    TEST_ASSERT_TRUE(fusion_core_push(&core, 1, &feature, received));
    TEST_ASSERT_EQUAL_INT(FUSION_NODE_ACTIVE,
                          fusion_core_node_status(&core, 1, 200));
    TEST_ASSERT_EQUAL_INT(FUSION_NODE_STALE,
                          fusion_core_node_status(&core, 1, 500));
}

static void test_sequence_reset_is_allowed_only_after_offline_interval(void)
{
    fusion_core_t core;
    sensing_feature_t feature = test_feature(100, 1.0f, 0.0f, 0.2f, 0.3f, 0.4f);

    fusion_core_init(&core);
    TEST_ASSERT_TRUE(fusion_core_push(&core, 1, &feature, 1000));
    feature.sequence = 1;
    TEST_ASSERT_FALSE(fusion_core_push(&core, 1, &feature, 4000));
    TEST_ASSERT_TRUE(fusion_core_push(&core, 1, &feature, 4001));
    TEST_ASSERT_EQUAL_INT(FUSION_NODE_ACTIVE,
                          fusion_core_node_status(&core, 1, 4001));
}

int main(void)
{
    test_init_and_invalid_arguments_are_safe();
    test_freshness_boundaries_use_coordinator_receive_time();
    test_rejects_duplicate_and_out_of_order_sequences_but_accepts_wrap();
    test_weighted_aggregate_and_impact_consensus();
    test_stale_zero_weight_and_non_finite_inputs_do_not_contribute();
    test_time_wrap_uses_unsigned_age();
    test_sequence_reset_is_allowed_only_after_offline_interval();

    return test_finish();
}
