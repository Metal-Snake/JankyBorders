#pragma once
#include <CoreFoundation/CoreFoundation.h>
#include <mach/mach.h>
#include <stdbool.h>
#include <stddef.h>

#define BS_NAME "git.felix.borders"
#define MACH_MESSAGE_MAX_PAYLOAD (1024U * 1024U)

struct mach_message {
  mach_msg_header_t header;
  mach_msg_size_t msgh_descriptor_count;
  mach_msg_ool_descriptor_t descriptor;
};

// Text a handler may write in reply to a request (see mach_send_request).
#define MACH_REPLY_MAX 2048U

struct mach_reply_message {
  mach_msg_header_t header;
  uint32_t length;
  char text[MACH_REPLY_MAX];
};

// reply is a buffer of reply_size bytes for the answer to a request, or
// NULL for a plain message that expects none.
#define MACH_HANDLER(name) void name(void* message, uint32_t len, \
                                     char* reply, size_t reply_size)
typedef MACH_HANDLER(mach_handler);

struct mach_server {
  bool is_running;
  ipc_space_t task;
  mach_port_t port;

  mach_handler* handler;
};

mach_port_t mach_get_bs_port(const char* bs_name);
bool mach_register_port(mach_port_t port, const char* name);
void mach_dispose_port(ipc_space_t task, mach_port_t* port);
bool mach_server_begin(struct mach_server* mach_server, mach_handler handler);
bool mach_send_message(mach_port_t port, void* message, uint32_t len);
// Sends a message and waits up to timeout_ms for the server's text reply.
// Returns false when the server did not answer, e.g. an older version that
// does not know the request.
bool mach_send_request(mach_port_t port,
                       void* message,
                       uint32_t len,
                       char* reply,
                       size_t reply_size,
                       uint32_t timeout_ms);
bool mach_message_get_payload(void* data,
                              size_t received_size,
                              void** payload,
                              uint32_t* payload_size);
void mach_destroy_received_message(void* data, size_t received_size);
bool mach_encode_arguments(int count,
                           char** arguments,
                           void** payload,
                           uint32_t* payload_size);
bool mach_decode_arguments(void* payload,
                           uint32_t payload_size,
                           char*** arguments,
                           int* count);
