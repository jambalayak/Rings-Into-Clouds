#include "rings_event_transaction_storage.h"

void *ric_test_c_transaction_storage_address(void)
{
    return (void *)ric_rings_event_transaction_get();
}

void *ric_test_c_workspace_storage_address(void)
{
    return (void *)ric_rings_event_workspace_get();
}
