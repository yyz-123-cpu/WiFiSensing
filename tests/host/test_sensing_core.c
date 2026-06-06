#include "sensing_core.h"
#include "test_common.h"

int main(void)
{
    TEST_ASSERT_EQUAL_INT(1, sensing_core_api_version());
    return test_finish();
}
