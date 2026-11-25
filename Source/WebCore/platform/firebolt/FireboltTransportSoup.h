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

#include <firebolt/IFireboltTextTransport.h>

#include <deque>
#include <functional>
#include <libsoup/soup.h>
#include <string>
#include <wtf/glib/GRefPtr.h>
#include <wtf/Noncopyable.h>
#include <wtf/Seconds.h>

namespace WebCore {

class FireboltTransportSoup final : public firebolt::IFireboltTextTransport {
    WTF_MAKE_NONCOPYABLE(FireboltTransportSoup);
public:
    explicit FireboltTransportSoup(const std::string& endpoint);
    ~FireboltTransportSoup() override;

    /* IFireboltTextTransport interface. All calls must be made on the main thread. */

    // Starts the asynchronous connection. Returns true if the connection is in progress or
    // already established, false only if the endpoint is invalid.
    bool open() override;

    // True as soon as open() started the connection, even if the handshake has not finished yet.
    // The status callback, in contrast, follows the real connection state.
    bool isConnected() override;
    void onConnectionStatusChanged(std::function<void(bool connected, const std::string& errorInfo)> callback) override;
    // Sends immediately when open, queues the message while connecting (flushed in order once
    // connected, dropped if the connection fails) and returns false if no connection was started.
    bool send(const std::string& message) override;
    void onMessageReceived(std::function<void(const std::string& message)> callback) override;
    // Closes the connection and drops the registered handlers, without notifying the connection status handler.
    void disconnect() override;
    /**/

    // Closes the connection like disconnect(), but keeps the handlers so open() can be called again,
    // and reports the disconnect through the connection status handler if a connection was active.
    void suspend();

    // Iterates the transport's private context (only libsoup work, no other WebKit code runs)
    // until condition() returns true or timeout expires. Returns the final value of condition().
    bool wait_until(std::function<bool()> condition, Seconds timeout);

private:
    void installContextSource();
    void removeContextSource();
    void onConnection(SoupWebsocketConnection*, GError*);
    void onClosed();
    bool closeConnection();
    void sendPendingMessages();
    void queuePendingMessage(const std::string&);
    void sendText(const std::string&);

    static constexpr size_t maxPendingMessages = 64;

    bool isConnecting() const { return !!m_cancellable; }
    bool isOpen() const;
    void notifyConnectionStatus(bool connected, const std::string& errorInfo);

    std::string m_endpoint;

    GRefPtr<GMainContext> m_context;
    GRefPtr<GSource> m_contextSource;

    GRefPtr<SoupSession> m_session;
    GRefPtr<SoupMessage> m_message;
    GRefPtr<GCancellable> m_cancellable;
    GRefPtr<SoupWebsocketConnection> m_connection;
    std::deque<std::string> m_pendingMessages;

    std::function<void(bool, const std::string&)> m_connectionStatusHandler;
    std::function<void(const std::string&)> m_messageHandler;
};

} // namespace WebCore
