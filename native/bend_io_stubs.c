/*
 * Bend runtime hooks for non-Bend builds (fallback and dispatcher binaries). Native sources
 * that are compiled with the Bend FFI declare io_res, io_eff and io_cstr; without a Bend
 * program these hooks are never reached, so they only need to link.
 */
#include <stdint.h>
#include <stddef.h>

typedef uintptr_t Term;
typedef void *Env;
typedef struct IoWork {
    int code;
    const char *text;
} IoWork;

Term term_pak(uint32_t cid, uint32_t value)
{
    return ((Term)cid << 32) | value;
}

Term io_res(Env env, IoWork *work, Term value)
{
    (void)env;
    (void)work;
    return value;
}

void io_eff(uint32_t id, Term (*fn)(Env, Term *, IoWork *))
{
    (void)id;
    (void)fn;
}

char *io_cstr(Env env, Term value, uint64_t *out_length)
{
    (void)env;
    (void)value;
    if (out_length)
        *out_length = 0u;
    return NULL;
}
