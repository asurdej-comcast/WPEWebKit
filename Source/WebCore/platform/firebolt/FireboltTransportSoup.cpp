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
#include "FireboltTransportSoup.h"

#include "Logging.h"
#include "NestedContextSource.h"
#include "../soup/SoupVersioning.h" // TODO: <WebCore/SoupVersioning.h>
#include <algorithm>
#include <wtf/MainThread.h>
#include <wtf/RunLoop.h>

namespace WebCore {

namespace {

class ContextScope {
    WTF_MAKE_NONCOPYABLE(ContextScope);
public:
    explicit ContextScope(GMainContext* context)
        : m_context(context)
    {
        g_main_context_push_thread_default(m_context);
    }

    ~ContextScope() { g_main_context_pop_thread_default(m_context); }

private:
    GMainContext* m_context;
};

} // namespace

FireboltTransportSoup::FireboltTransportSoup(const std::string& endpoint)
    : m_endpoint(endpoint)
    , m_context(adoptGRef(g_main_context_new()))
{
    ContextScope scope(m_context.get());
    m_session = adoptGRef(soup_session_new());
}

FireboltTransportSoup::~FireboltTransportSoup()
{
    disconnect();

    removeContextSource();

    ContextScope scope(m_context.get());
    m_session = nullptr;
}

void FireboltTransportSoup::installContextSource()
{
    if (m_contextSource)
        return;

    g_main_context_acquire(m_context.get());
    m_contextSource = adoptGRef(nested_context_source_new(m_context.get()));
    g_source_set_name(m_contextSource.get(), "FireboltTransportSoup");
    g_source_attach(m_contextSource.get(), RunLoop::main().mainContext());
}

void FireboltTransportSoup::removeContextSource()
{
    if (!m_contextSource)
        return;

    g_source_destroy(m_contextSource.get());
    m_contextSource = nullptr;
    g_main_context_release(m_context.get());
}

bool FireboltTransportSoup::isOpen() const
{
    return m_connection && soup_websocket_connection_get_state(m_connection.get()) == SOUP_WEBSOCKET_STATE_OPEN;
}

bool FireboltTransportSoup::isConnected()
{
    return isConnecting() || isOpen();
}

void FireboltTransportSoup::onConnectionStatusChanged(std::function<void(bool connected, const std::string& errorInfo)> callback)
{
    m_connectionStatusHandler = WTFMove(callback);
}

void FireboltTransportSoup::onMessageReceived(std::function<void(const std::string& message)> callback)
{
    m_messageHandler = WTFMove(callback);
}

void FireboltTransportSoup::notifyConnectionStatus(bool connected, const std::string& errorInfo)
{
    // Copy so the handler can safely replace itself while being called.
    auto handler = m_connectionStatusHandler;
    if (handler)
        handler(connected, errorInfo);
}

bool FireboltTransportSoup::open()
{
    ASSERT(isMainThread());

    if (isConnecting() || isOpen())
        return true;

    ContextScope scope(m_context.get());
    m_message = adoptGRef(soup_message_new(SOUP_METHOD_GET, m_endpoint.c_str()));
    if (!m_message) {
        RELEASE_LOG_ERROR(Firebolt, "FireboltTransportSoup: invalid endpoint '%s'", m_endpoint.c_str());
        return false;
    }

    installContextSource();

    RELEASE_LOG(Firebolt, "FireboltTransportSoup: connecting to %s", m_endpoint.c_str());
    m_cancellable = adoptGRef(g_cancellable_new());
    soup_session_websocket_connect_async(m_session.get(), m_message.get(), nullptr, nullptr, G_PRIORITY_DEFAULT, m_cancellable.get(),
        [](GObject* source, GAsyncResult* result, gpointer data) {
            GError *error = nullptr;
            SoupWebsocketConnection* connection = soup_session_websocket_connect_finish(SOUP_SESSION(source), result, &error);
            if (error && g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
                // cancelled, userData may not be valid anymore
                g_error_free(error);
                return;
            }
            auto* self = static_cast<FireboltTransportSoup*>(data);
            self->onConnection(connection, error);
            if (error)
                g_error_free(error);
        }, this);
    return true;
}

void FireboltTransportSoup::onConnection(SoupWebsocketConnection* connection, GError* error)
{
    m_cancellable = nullptr;
    m_message = nullptr;
    if (!connection) {
        std::string errorInfo = error ? error->message : "unknown error";
        RELEASE_LOG_ERROR(Firebolt, "FireboltTransportSoup: connect failed: %s", errorInfo.c_str());
        m_pendingMessages.clear();
        notifyConnectionStatus(false, errorInfo);
        return;
    }

    m_connection = adoptGRef(connection);
    RELEASE_LOG(Firebolt, "FireboltTransportSoup: connected, %zu pending message(s) to send", m_pendingMessages.size());

    soup_websocket_connection_set_keepalive_interval(m_connection.get(), 5);

    g_signal_connect(m_connection.get(), "message", G_CALLBACK(+[](SoupWebsocketConnection*, gint type, GBytes* bytes, gpointer data) {
        if (type != SOUP_WEBSOCKET_DATA_TEXT)
            return;
        auto* self = static_cast<FireboltTransportSoup*>(data);
        gsize size = 0;
        auto* text = static_cast<const char*>(g_bytes_get_data(bytes, &size));
        RELEASE_LOG(Firebolt, "FireboltTransportSoup: received: %.*s", static_cast<int>(size), text);        if (self->m_messageHandler)
            self->m_messageHandler(std::string(text, size));
    }), this);
    g_signal_connect(m_connection.get(), "closed", G_CALLBACK(+[](SoupWebsocketConnection*, gpointer data) {
        static_cast<FireboltTransportSoup*>(data)->onClosed();
    }), this);
    g_signal_connect(m_connection.get(), "error", G_CALLBACK(+[](SoupWebsocketConnection*, GError* error, gpointer) {
        RELEASE_LOG_ERROR(Firebolt, "FireboltTransportSoup: connection error: %s", error ? error->message : "unknown error");
    }), this);

    sendPendingMessages();

    notifyConnectionStatus(true, std::string());
}

void FireboltTransportSoup::queuePendingMessage(const std::string& message)
{
    if (m_pendingMessages.size() >= maxPendingMessages) {
        RELEASE_LOG_ERROR(Firebolt, "FireboltTransportSoup: pending queue full (%zu), dropping the oldest message", maxPendingMessages);
        m_pendingMessages.pop_front();
    }
    m_pendingMessages.push_back(message);
}

void FireboltTransportSoup::sendText(const std::string& message)
{
    ASSERT(m_connection);
    ContextScope scope(m_context.get());
    RELEASE_LOG(Firebolt, "FireboltTransportSoup: sending: %s", message.c_str());
    soup_websocket_connection_send_text(m_connection.get(), message.c_str());
}

void FireboltTransportSoup::sendPendingMessages()
{
    // Messages queued by send() while the connection was being established.
    auto pending = WTFMove(m_pendingMessages);
    m_pendingMessages.clear();
    for (const auto& message : pending)
        sendText(message);
}

void FireboltTransportSoup::onClosed()
{
    RELEASE_LOG(Firebolt, "FireboltTransportSoup: connection closed by peer");
    m_connection = nullptr;
    m_pendingMessages.clear();

    notifyConnectionStatus(false, "connection closed");
}

void FireboltTransportSoup::disconnect()
{
    m_connectionStatusHandler = nullptr;
    m_messageHandler = nullptr;
    closeConnection();
}

void FireboltTransportSoup::suspend()
{
    if (closeConnection())
        notifyConnectionStatus(false, "disconnected");
}

bool FireboltTransportSoup::closeConnection()
{
    ASSERT(isMainThread());

    RELEASE_LOG(Firebolt, "FireboltTransportSoup: closing connection");

    m_pendingMessages.clear();

    ContextScope scope(m_context.get());

    if (m_cancellable) {
        // Connection not finished yet: abort the pending request. The cancelled callback is still
        // dispatched on m_context by m_contextSource, which is kept until the destructor.
        g_cancellable_cancel(m_cancellable.get());
        m_cancellable = nullptr;
        m_message = nullptr;
        return true;
    }

    if (!m_connection)
        return false;

    // Detached first so the "closed" signal does not report this disconnect as a connection loss.
    g_signal_handlers_disconnect_by_data(m_connection.get(), this);
    bool wasOpen = soup_websocket_connection_get_state(m_connection.get()) == SOUP_WEBSOCKET_STATE_OPEN;
    if (wasOpen)
        soup_websocket_connection_close(m_connection.get(), SOUP_WEBSOCKET_CLOSE_NORMAL, nullptr);
    m_connection = nullptr;
    return wasOpen;
}

bool FireboltTransportSoup::wait_until(std::function<bool()> condition, Seconds timeout)
{
    ASSERT(isMainThread());

    if (condition())
        return true;

    ContextScope scope(m_context.get());

    bool timedOut = false;
    GRefPtr<GSource> timer = adoptGRef(g_timeout_source_new(timeout.millisecondsAs<guint>()));
    g_source_set_callback(timer.get(), [](gpointer data) -> gboolean {
        *static_cast<bool*>(data) = true;
        return G_SOURCE_REMOVE;
    }, &timedOut, nullptr);
    g_source_attach(timer.get(), m_context.get());

    bool satisfied = false;
    while (!(satisfied = condition()) && !timedOut)
        g_main_context_iteration(m_context.get(), TRUE);

    g_source_destroy(timer.get());
    return satisfied;
}

bool FireboltTransportSoup::send(const std::string& message)
{
    ASSERT(isMainThread());

    if (isConnecting()) {
        queuePendingMessage(message);
        return true;
    }

    if (!isOpen()) {
        RELEASE_LOG_ERROR(Firebolt, "FireboltTransportSoup: send failed: connection not started");
        return false;
    }

    sendText(message);
    return true;
}

} // namespace WebCore
