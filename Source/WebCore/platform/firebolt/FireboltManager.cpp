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
#include "FireboltManager.h"

#include "FireboltDevice.h"
#include "FireboltTransportSoup.h"
#include "Logging.h"
#include <firebolt/core/FireboltClient.h>
#include <stdlib.h>
#include <wtf/MainThread.h>
#include <wtf/NeverDestroyed.h>

namespace WebCore {

static std::string fireboltEndpoint()
{
    const char* endpoint = getenv("FIREBOLT_ENDPOINT");
    return endpoint ? endpoint : "";
}

FireboltManager& FireboltManager::singleton()
{
    RELEASE_ASSERT(isMainThread());

    static NeverDestroyed<FireboltManager> manager;
    return manager;
}

FireboltManager::FireboltManager()
    : m_transport(std::make_shared<FireboltTransportSoup>(fireboltEndpoint()))
    , m_client(std::make_unique<firebolt::core::FireboltClient>(m_transport))
    , m_device(makeUnique<FireboltDevice>(*m_client, *m_transport))
{
}

FireboltManager::~FireboltManager()
{
    m_device = nullptr;
    m_client->shutdown();
}

void FireboltManager::suspend()
{
    RELEASE_LOG(Firebolt, "FireboltManager: suspend");
    m_transport->suspend();
}

void FireboltManager::resume()
{
    RELEASE_LOG(Firebolt, "FireboltManager: resume");
}

} // namespace WebCore
