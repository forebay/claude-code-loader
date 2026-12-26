#include "managed_here.h"

#include "system.h"

managed_place managed_place_here(void) {
    return claude_managed_place(IS_MAC);
}
