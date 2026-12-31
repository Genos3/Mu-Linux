#include "DataPrefetch.h"

// Port-only background Data/ prefetch thread removed; the loader opens files
// on demand as in the original client.
void StartDataPrefetch(const char*) {}
