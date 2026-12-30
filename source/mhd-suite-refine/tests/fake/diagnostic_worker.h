// Instead of starting a worker: counts the request and answers it with g_reply.
#ifndef DIAGNOSTIC_WORKER_H
#define DIAGNOSTIC_WORKER_H
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <string.h>
#include <string>
#include <unistd.h>
extern int g_started;
extern std::string g_mode, g_reply;
static inline pid_t launch(const char* const* args, int output) {
    ++g_started;
    g_mode = std::string(args[3]) + (args[4] ? std::string(" ") + args[4] : "");
    if (write(output, g_reply.data(), g_reply.size()) < 0) return -1;
    return 0x7ffffff0;   // no such process: the plugin sees it as ended
}
#endif
