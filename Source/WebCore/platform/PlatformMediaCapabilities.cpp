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
#include "PlatformMediaCapabilities.h"

#include "Logging.h"
#include <wtf/text/StringBuilder.h>

#if USE(FIREBOLT)
#include "FireboltManager.h"
#include "FireboltDevice.h"
#endif

#if PLATFORM(WPE)
#include "PlatformScreen.h"
#include "ScreenProperties.h"
#endif

namespace WebCore {

String hdrFormatsToString(OptionSet<HDRFormat> formats)
{
    StringBuilder builder;
    auto append = [&](HDRFormat format, ASCIILiteral name) {
        if (!formats.contains(format))
            return;
        if (!builder.isEmpty())
            builder.append(',');
        builder.append(name);
    };
    append(HDRFormat::Hdr10, "hdr10"_s);
    append(HDRFormat::Hdr10Plus, "hdr10plus"_s);
    append(HDRFormat::DolbyVision, "dolbyvision"_s);
    append(HDRFormat::Hlg, "hlg"_s);
    return builder.isEmpty() ? "none"_s : builder.toString();
}

std::optional<OptionSet<HDRFormat>> platformSupportedHDRFormats()
{
#if USE(FIREBOLT)
    if (auto hdrFormats = FireboltManager::singleton().device().hdr()) {
        RELEASE_LOG(Firebolt, "HDR formats from Firebolt: %s", hdrFormatsToString(*hdrFormats).utf8().data());
        return hdrFormats;
    }
#endif

#if PLATFORM(WPE)
    // Not reported by Firebolt: all or nothing, depending on the screenSupportsHDR setting.
    auto* data = screenData(primaryScreenDisplayID());
    OptionSet<HDRFormat> formats;
    if (data && data->screenSupportsHighDynamicRange)
        formats = { HDRFormat::Hdr10, HDRFormat::Hdr10Plus, HDRFormat::DolbyVision, HDRFormat::Hlg };
    return formats;
#endif

    return std::nullopt;
}

} // namespace WebCore
