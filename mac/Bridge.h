// The C face of src/job.hpp, so Swift can run the codec.
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct PithJob PithJob;
PithJob* pith_start(const char* path, int smallest, const char* into);  // into: a folder for the result, or "" for beside the original
double pith_part(PithJob*);          // how far along, 0 to 1
int pith_finished(PithJob*);         // the calls below are for after this is 1
void pith_stop(PithJob*);
const char* pith_error(PithJob*);    // empty if it worked
const char* pith_saved(PithJob*);    // full path of the new file
uint64_t pith_in_size(PithJob*);
uint64_t pith_out_size(PithJob*);
double pith_seconds(PithJob*);
void pith_free(PithJob*);            // stops it first if it is still running
const char* pith_note(PithJob*);     // something to know about a job that worked, or empty
int pith_is_packed(const char* path);
#ifdef __cplusplus
}
#endif
