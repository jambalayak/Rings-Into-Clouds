#include <assert.h>
#include "rings_event_transaction_storage.h"

extern "C" void *ric_test_c_transaction_storage_address(void);
extern "C" void *ric_test_c_workspace_storage_address(void);

int main()
{
    assert(ric_test_c_transaction_storage_address() ==
           (void *)&ric_rings_event_storage.transaction);
    assert(ric_test_c_workspace_storage_address() ==
           (void *)&ric_rings_event_storage.workspace);
    assert((void *)&ric_rings_event_storage.transaction ==
           (void *)&ric_rings_event_storage.workspace);
    return 0;
}
