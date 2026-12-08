
#pragma once

#include <sys/types.h>
#include <string>
#include <ctime>
#include <cstddef>

class CGIprocess {
    private:
        pid_t pid;
        int clientFd;

        int stdinFd;
        int stdoutFd;

        std::string inputBuffer;
        size_t inputOffset;

        std::string outputBuffer;

        struct timespec startTime;
        int timeoutSeconds;

        bool childExited;
        bool stdoutClosed;
        bool timedOut;
        int exitStatus;

        CGIprocess(const CGIprocess &other);
        CGIprocess &operator=(const CGIprocess &other);

    public:
        CGIprocess(pid_t pid, int clientFd, int stdinFd, int stdoutFd, int timeoutSeconds);
        ~CGIprocess();
        
        /* Status Checkers */
        bool isChildExited() const;
        bool isStdoutClosed() const;
        bool isTimedOut() const;
        
        /* Getters */
        int getExitStatus() const;
        size_t getInputOffset() const;
        pid_t getPid() const;
        int getClientFd() const;
        int getStdinFd() const;
        int getStdoutFd() const;
        const std::string &getInputBuffer() const;
        const std::string &getOutputBuffer() const;

        /* Setters */
        void setInputBuffer(const std::string &buffer);
        void setClientFd(int fd);
        void setChildExited(bool value);
        void setStdoutClosed(bool value);
        void setTimedOut(bool value);
        void setExitStatus(int status);
        void setStdinFd(int fd);
        void setStdoutFd(int fd);

        void advanceInputOffset(size_t bytes);
        void appendOutput(const char *data, size_t size);

        void closeStdin();
        void closeStdout();

        bool hasTimedOut() const;
};
