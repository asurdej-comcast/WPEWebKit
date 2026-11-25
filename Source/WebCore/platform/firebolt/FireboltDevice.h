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

#pragma once

#include "PlatformMediaCapabilities.h"
#include <memory>
#include <optional>
#include <wtf/FastMalloc.h>
#include <wtf/MonotonicTime.h>
#include <wtf/OptionSet.h>

namespace firebolt {
namespace common {
class FireboltSubscription;
}
namespace core {
class FireboltClient;
namespace device {
struct HdrCapabilities;
class IDevice;
}
}
}

namespace WebCore {

class FireboltTransportSoup;

class FireboltDevice final {
    WTF_MAKE_FAST_ALLOCATED;
public:
    FireboltDevice(firebolt::core::FireboltClient&, FireboltTransportSoup&);
    ~FireboltDevice();

    std::optional<OptionSet<HDRFormat>> hdr();

private:
    void setHdr(const firebolt::core::device::HdrCapabilities&);

    std::optional<OptionSet<HDRFormat>> m_hdrFormats; // last known HDR formats supported, empty until fetched
    bool m_hdrFormatsValid { false }; // false after a subscription cancel, forces a new request
    std::unique_ptr<firebolt::common::FireboltSubscription> m_hdrSubscription;
    std::optional<MonotonicTime> m_lastHdrRequest;

    FireboltTransportSoup& m_transport;
    firebolt::core::device::IDevice& m_device;
};

} // namespace WebCore
