#include "Bridge.h"

#include "../src/job.hpp"

struct PithJob {
    Job job;
    std::string saved;
};
PithJob* pith_start(const char* path, int smallest, const char* into) {
    PithJob* p = new PithJob;
    p->job.start(path, smallest != 0, into);
    return p;
}
double pith_part(PithJob* p) { return p->job.part(); }
int pith_finished(PithJob* p) { return p->job.finished; }
void pith_stop(PithJob* p) { p->job.progress.stop = true; }
const char* pith_error(PithJob* p) { return p->job.error.c_str(); }
const char* pith_saved(PithJob* p) {
    p->saved = p->job.saved_path.string();
    return p->saved.c_str();
}
uint64_t pith_in_size(PithJob* p) { return p->job.in_size; }
uint64_t pith_out_size(PithJob* p) { return p->job.out_size; }
double pith_seconds(PithJob* p) { return p->job.seconds; }
void pith_free(PithJob* p) { delete p; }
const char* pith_note(PithJob* p) { return p->job.note.c_str(); }
int pith_is_packed(const char* path) { return packed(path); }
