/* Copyright (C) 2026 RDK Management.  All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS ``AS IS''
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE COPYRIGHT HOLDERS. OR
 * CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
 * EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
 * PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
 * OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "config.h"
#include "NestedContextSource.h"

typedef struct {
    GSource parent;
    GMainContext* inner;
    GPollFD* fds;
    gint nFds;
    gint fdsCapacity;
    gint priority;
    gboolean checked;
} NestedContextSource;

static void removeAllFds(NestedContextSource* self)
{
    for (gint i = 0; i < self->nFds; ++i)
        g_source_remove_poll(&self->parent, &self->fds[i]);
    self->nFds = 0;
}

static gboolean contextSourcePrepare(GSource* source, gint* timeout)
{
    auto* self = reinterpret_cast<NestedContextSource*>(source);
    removeAllFds(self);

    gboolean ready = g_main_context_prepare(self->inner, &self->priority);

    gint innerTimeout = -1;
    gint count;
    // The count can change between queries, so grow the array until it fits.
    while ((count = g_main_context_query(self->inner, self->priority, &innerTimeout, self->fds, self->fdsCapacity)) > self->fdsCapacity) {
        self->fds = g_renew(GPollFD, self->fds, count);
        self->fdsCapacity = count;
    }

    self->nFds = count;
    for (gint i = 0; i < self->nFds; ++i)
        g_source_add_poll(source, &self->fds[i]);

    self->checked = FALSE;
    *timeout = ready ? 0 : innerTimeout;
    return ready;
}

static gboolean contextSourceCheck(GSource* source)
{
    auto* self = reinterpret_cast<NestedContextSource*>(source);
    self->checked = TRUE;
    return g_main_context_check(self->inner, self->priority, self->fds, self->nFds);
}

static gboolean contextSourceDispatch(GSource* source, GSourceFunc, gpointer)
{
    auto* self = reinterpret_cast<NestedContextSource*>(source);
    // GLib skips check() source func when prepare() returned TRUE
    // but we still need to call g_main_context_check() on the inner context since
    // it is part of standard GLib main context iteration.
    if (!self->checked)
        g_main_context_check(self->inner, self->priority, self->fds, self->nFds);

    g_main_context_push_thread_default(self->inner);
    g_main_context_dispatch(self->inner);
    g_main_context_pop_thread_default(self->inner);
    return G_SOURCE_CONTINUE;
}

static void contextSourceFinalize(GSource* source)
{
    auto* self = reinterpret_cast<NestedContextSource*>(source);
    // The poll records were already removed from the outer context when the source was destroyed.
    g_free(self->fds);
    g_clear_pointer(&self->inner, g_main_context_unref);
}

static GSourceFuncs contextSourceFuncs = {
    contextSourcePrepare,
    contextSourceCheck,
    contextSourceDispatch,
    contextSourceFinalize,
    nullptr,
    nullptr
};

GSource* nested_context_source_new(GMainContext* inner)
{
    g_return_val_if_fail(inner, nullptr);

    GSource* source = g_source_new(&contextSourceFuncs, sizeof(NestedContextSource));
    reinterpret_cast<NestedContextSource*>(source)->inner = g_main_context_ref(inner);
    return source;
}
