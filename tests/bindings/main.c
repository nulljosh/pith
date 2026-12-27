// stdin to stdout through the C binding: c packs, s packs smallest, d unpacks.
#include <stdio.h>
#include <stdlib.h>

#include "../../bindings/pith.h"

int main(int argc, char** argv) {
    size_t size = 0, room = 1 << 16, got;
    uint8_t* in = malloc(room);
    while (in && (got = fread(in + size, 1, room - size, stdin)) > 0) {
        size += got;
        if (size == room) in = realloc(in, room *= 2);
    }
    if (!in || argc != 2) return 2;
    uint8_t* out;
    size_t out_size;
    const char* why = argv[1][0] == 'd' ? pith_unpack(in, size, &out, &out_size)
                                        : pith_pack(in, size, argv[1][0] == 's', &out, &out_size);
    free(in);
    if (why) {
        fprintf(stderr, "%s\n", why);
        return 1;
    }
    const int ok = fwrite(out, 1, out_size, stdout) == out_size && fflush(stdout) == 0;
    pith_free_bytes(out);
    return ok ? 0 : 2;
}
