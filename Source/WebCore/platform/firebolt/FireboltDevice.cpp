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
#include "FireboltDevice.h"

#include "FireboltTransportSoup.h"
#include "Logging.h"
#include <firebolt/core/Device.h>
#include <firebolt/core/FireboltClient.h>
#include <wtf/MainThread.h>
#include <wtf/Seconds.h>

namespace WebCore {

static constexpr Seconds s_hdrRequestRetryInterval = 5_s;
static constexpr Seconds s_hdrRequestTimeout = 500_ms;

FireboltDevice::FireboltDevice(firebolt::core::FireboltClient& client, FireboltTransportSoup& transport)
    : m_transport(transport)
    , m_device(firebolt::core::device::DeviceInterface(client))
{
}

FireboltDevice::~FireboltDevice() = default;

std::optional<OptionSet<HDRFormat>> FireboltDevice::hdr()
{
    if (m_hdrFormatsValid) {
        ASSERT(m_hdrFormats.has_value());
        return m_hdrFormats;
    }

    auto now = MonotonicTime::now();
    if (m_lastHdrRequest && now - *m_lastHdrRequest < s_hdrRequestRetryInterval) {
        // the best we can do is to return the last known HDR formats
        RELEASE_LOG(Firebolt, "FireboltDevice: HDR request throttled, returning last known formats: %s", m_hdrFormats ? hdrFormatsToString(*m_hdrFormats).utf8().data() : "unknown");
        return m_hdrFormats;
    }
    m_lastHdrRequest = now;
    RELEASE_LOG(Firebolt, "FireboltDevice: requesting HDR capabilities");

    if (!m_hdrSubscription) {
        m_hdrSubscription = std::make_unique<firebolt::common::FireboltSubscription>(m_device.OnHdrChanged([this](const firebolt::core::device::HdrCapabilities& value, bool cancelled) {
            if (cancelled) {
                RELEASE_LOG(Firebolt, "FireboltDevice: HDR subscription cancelled");
                m_hdrFormatsValid = false;
                m_hdrSubscription.reset();
                return;
            }
            RELEASE_LOG(Firebolt, "FireboltDevice: HDR changed notification");
            setHdr(value);
        }));
        if (!m_hdrSubscription->IsValid()) {
            RELEASE_LOG_ERROR(Firebolt, "FireboltDevice: HDR subscription failed");
            m_hdrSubscription.reset();
        }
    }

    auto operation = m_device.GetHdr();
    bool ready = m_transport.wait_until([&operation]() { return operation.IsCompleted(); }, s_hdrRequestTimeout);
    if (!ready) {
        RELEASE_LOG_ERROR(Firebolt, "FireboltDevice: HDR request timed out after %.0f ms, last known formats: %s", s_hdrRequestTimeout.milliseconds(), m_hdrFormats ? hdrFormatsToString(*m_hdrFormats).utf8().data() : "unknown");
        operation.Then([this](const firebolt::common::FireboltResult<firebolt::core::device::HdrCapabilities>& result) {
            if (result.IsFailure()) {
                RELEASE_LOG_ERROR(Firebolt, "FireboltDevice: late HDR response is a failure");
                return;
            }
            setHdr(result.Value());
        });
        return m_hdrFormats;
    }
    auto result = operation.Get(std::chrono::milliseconds(0));
    if (result.IsFailure()) {
        RELEASE_LOG_ERROR(Firebolt, "FireboltDevice: HDR request failed, last known formats: %s", m_hdrFormats ? hdrFormatsToString(*m_hdrFormats).utf8().data() : "unknown");
        return m_hdrFormats;
    }

    setHdr(result.Value());

    return m_hdrFormats;
}

void FireboltDevice::setHdr(const firebolt::core::device::HdrCapabilities& value)
{
    OptionSet<HDRFormat> formats;
    if (value.hdr10)
        formats.add(HDRFormat::Hdr10);
    if (value.hdr10Plus)
        formats.add(HDRFormat::Hdr10Plus);
    if (value.dolbyVision)
        formats.add(HDRFormat::DolbyVision);
    if (value.hlg)
        formats.add(HDRFormat::Hlg);

    m_hdrFormats = formats;
    m_hdrFormatsValid = true;
    RELEASE_LOG(Firebolt, "FireboltDevice: HDR formats set: %s", hdrFormatsToString(formats).utf8().data());
}

} // namespace WebCore
