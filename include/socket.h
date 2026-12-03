/**
 * @file socket.h
 * @brief Cross-platform socket programming utilities.
 */

#ifndef SOCKET_H
#define SOCKET_H

// for SO_REUSEPORT
#ifndef _GNU_SOURCE
    #define _GNU_SOURCE
#endif

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "platform.h"

#if defined(__cplusplus)
extern "C" {
#endif

#ifndef _WIN32
    #include <arpa/inet.h>
    #include <fcntl.h>
    #include <netinet/in.h>
    #include <sys/socket.h>
    #include <sys/types.h>
    #include <unistd.h>
#endif
// On Windows, platform.h already includes winsock2 \u2192 mswsock \u2192
// windows \u2192 ws2tcpip in the correct order.

/**
 * @brief Cross-platform socket handle.
 *
 * On Windows @c handle is a @c SOCKET; on Unix it is a file descriptor. The
 * struct is managed by socket_create()/socket_close().
 */
typedef struct {
#ifdef _WIN32
    SOCKET handle;
#else
    int handle;
#endif
} Socket;

/**
 * @brief Initializes the platform socket layer.
 *
 * Calls WSAStartup() on Windows and does nothing on Unix.
 */
void socket_initialize(void);

/**
 * @brief Releases the platform socket layer.
 *
 * Calls WSACleanup() on Windows and does nothing on Unix.
 */
void socket_cleanup(void);

/**
 * @brief Creates a socket and wraps it in a heap-allocated handle.
 * @param domain Address family (for example AF_INET).
 * @param type Socket type (for example SOCK_STREAM).
 * @param protocol Protocol (0 selects the default for @p type).
 * @return New socket handle, or NULL on error.
 */
Socket* socket_create(int domain, int type, int protocol);

/**
 * @brief Closes a socket and frees its wrapper.
 * @param sock Socket to close. NULL is a safe no-op.
 * @return 0 on success; -1 on error. The wrapper is freed regardless.
 */
int socket_close(Socket* sock);

/**
 * @brief Binds a socket to a local address.
 * @param sock Socket to bind.
 * @param addr Address to bind to.
 * @param addrlen Size of @p addr in bytes.
 * @return 0 on success; -1 on error (including invalid arguments).
 * @note Failures are always reported; a failed bind never returns 0.
 */
int socket_bind(Socket* sock, const struct sockaddr* addr, socklen_t addrlen);

/**
 * @brief Marks a bound socket as listening for incoming connections.
 * @param sock Socket to listen on.
 * @param backlog Maximum pending-connection queue length. Must be non-negative.
 * @return 0 on success; -1 on error.
 */
int socket_listen(Socket* sock, int backlog);

/**
 * @brief Accepts an incoming connection.
 * @param sock Listening socket.
 * @param addr Optional output for the peer address.
 * @param addrlen Optional in/out size for @p addr.
 * @return New connected socket, or NULL on error.
 * @note Destroy the result with socket_close().
 */
Socket* socket_accept(Socket* sock, struct sockaddr* addr, socklen_t* addrlen);

/**
 * @brief Connects a socket to a remote address.
 * @param sock Socket to connect.
 * @param addr Destination address.
 * @param addrlen Size of @p addr in bytes.
 * @return 0 on success; -1 on error.
 */
int socket_connect(Socket* sock, const struct sockaddr* addr, socklen_t addrlen);

/**
 * @brief Receives bytes from a socket.
 * @param sock Connected socket.
 * @param buffer Destination buffer.
 * @param size Capacity of @p buffer in bytes.
 * @param flags Platform receive flags.
 * @return Number of bytes received, 0 on orderly shutdown, or -1 on error.
 */
ssize_t socket_recv(Socket* sock, void* buffer, size_t size, int flags);

/**
 * @brief Sends bytes on a socket.
 * @param sock Connected socket.
 * @param buffer Source buffer.
 * @param size Number of bytes to send.
 * @param flags Platform send flags.
 * @return Number of bytes sent, or -1 on error.
 */
ssize_t socket_send(Socket* sock, const void* buffer, size_t size, int flags);

/**
 * @brief Returns the native descriptor/handle.
 * @param sock Socket to inspect.
 * @return Native handle, or -1 when @p sock is NULL.
 */
int socket_fd(Socket* sock);

/**
 * @brief Returns the last socket error code.
 * @return WSAGetLastError() on Windows, errno on Unix.
 */
int socket_error(void);

/**
 * @brief Formats a socket error code into a caller-provided buffer.
 * @param err Error code returned by socket_error().
 * @param buffer Destination buffer.
 * @param size Capacity of @p buffer in bytes.
 */
void socket_strerror(int err, char* buffer, size_t size);

/**
 * @brief Reads a socket option.
 * @param sock Socket to query.
 * @param level Protocol level (for example SOL_SOCKET).
 * @param optname Option name.
 * @param optval Output buffer.
 * @param optlen In/out size of @p optval.
 * @return 0 on success; -1 on error.
 */
int socket_get_option(Socket* sock, int level, int optname, void* optval, socklen_t* optlen);

/**
 * @brief Enables or disables local address/port reuse.
 * @param sock Socket to configure.
 * @param enable Nonzero to enable SO_REUSEADDR/SO_REUSEPORT.
 * @return 0 on success; -1 on error.
 */
int socket_reuse_port(Socket* sock, int enable);

/**
 * @brief Sets a socket option.
 * @param sock Socket to configure.
 * @param level Protocol level (for example SOL_SOCKET).
 * @param optname Option name.
 * @param optval Option value buffer.
 * @param optlen Size of @p optval in bytes.
 * @return 0 on success; -1 on error.
 */
int socket_set_option(Socket* sock, int level, int optname, const void* optval, socklen_t optlen);

/**
 * @brief Gets the local address of a socket.
 * @param sock Socket to query.
 * @param addr Output address buffer.
 * @param addrlen In/out size of @p addr.
 * @return 0 on success; -1 on error.
 */
int socket_get_address(Socket* sock, struct sockaddr* addr, socklen_t* addrlen);

/**
 * @brief Gets the peer address of a connected socket.
 * @param sock Socket to query.
 * @param addr Output address buffer.
 * @param addrlen In/out size of @p addr.
 * @return 0 on success; -1 on error.
 */
int socket_get_peer_address(Socket* sock, struct sockaddr* addr, socklen_t* addrlen);

/**
 * @brief Returns the socket address family.
 * @param sock Socket to inspect.
 * @return Address family, or -1 when @p sock is NULL.
 */
int socket_family(Socket* sock);

/**
 * @brief Returns the socket type.
 * @param sock Socket to inspect.
 * @return Socket type, or -1 when @p sock is NULL.
 */
int socket_type(Socket* sock);

/**
 * @brief Enables or disables non-blocking mode.
 * @param sock Socket to configure.
 * @param enable 1 to enable non-blocking, 0 to restore blocking mode.
 * @return 0 on success; -1 on error (or if @p sock is NULL).
 */
int socket_set_non_blocking(Socket* sock, int enable);

/**
 * Allocates and fills an IPv4 sockaddr from a dotted-quad string.
 * @param ip   Dotted-quad IPv4 address ("127.0.0.1"). Must be valid.
 * @param port Port in host byte order.
 * @return Newly allocated address on success (caller frees with free()),
 *         NULL if ip is NULL/invalid or on allocation failure.
 */
struct sockaddr_in* socket_ipv4_address(const char* ip, uint16_t port);

/**
 * Allocates and fills an IPv6 sockaddr from an IPv6 text representation.
 * @param ip   IPv6 address string ("::1"). Must be valid.
 * @param port Port in host byte order.
 * @return Newly allocated address on success (caller frees with free()),
 *         NULL if ip is NULL/invalid or on allocation failure.
 */
struct sockaddr_in6* socket_ipv6_address(const char* ip, uint16_t port);

#if defined(__cplusplus)
}
#endif

#endif  // SOCKET_H
