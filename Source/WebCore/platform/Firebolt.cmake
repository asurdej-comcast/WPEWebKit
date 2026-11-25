list(APPEND WebCore_PRIVATE_INCLUDE_DIRECTORIES
    "${WEBCORE_DIR}/platform/firebolt"
)

list(APPEND WebCore_SOURCES
    platform/firebolt/FireboltTransportSoup.cpp
    platform/firebolt/FireboltDevice.cpp
    platform/firebolt/FireboltManager.cpp

    platform/firebolt/NestedContextSource.cpp
)

list(APPEND WebCore_PRIVATE_FRAMEWORK_HEADERS
    platform/firebolt/FireboltManager.h
)

list(APPEND WebCore_SYSTEM_INCLUDE_DIRECTORIES
    ${LIBSOUP_INCLUDE_DIRS}
)

list(APPEND WebCore_LIBRARIES
    ${LIBSOUP_LIBRARIES}
    firebolt-core-client
    firebolt-common
)
