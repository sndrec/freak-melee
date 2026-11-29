// Force-included for a few sources that define file-scope helpers named like libc
// functions: pull in the libc declarations first, then rename the helpers.
#include <string.h>
#include <strings.h>
#include <sys/select.h>
#include <unistd.h>
#define index fm_index
#define select fm_select
