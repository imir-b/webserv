
#include "../headers/CGIprocess.hpp"

#include <unistd.h>
#include <time.h>

CGIprocess::CGIprocess(pid_t processPid, int client, int inputFd, int outputFd, int timeout)
    : pid(processPid),
      clientFd(client),
      stdinFd(inputFd),
      stdoutFd(outputFd),
      inputOffset(0),
      timeoutSeconds(timeout),
      childExited(false),
      stdoutClosed(false),
      timedOut(false),
      exitStatus(0)
{
    clock_gettime(CLOCK_MONOTONIC, &startTime);
}

CGIprocess::~CGIprocess()
{
    closeStdin();
    closeStdout();
}

CGIprocess::CGIprocess(const CGIprocess &other)
	: pid(other.pid),
	  clientFd(other.clientFd),
	  stdinFd(other.stdinFd),
	  stdoutFd(other.stdoutFd),
	  inputBuffer(other.inputBuffer),
	  inputOffset(other.inputOffset),
	  outputBuffer(other.outputBuffer),
	  startTime(other.startTime),
	  timeoutSeconds(other.timeoutSeconds),
	  childExited(other.childExited),
	  stdoutClosed(other.stdoutClosed),
	  timedOut(other.timedOut),
	  exitStatus(other.exitStatus)
{
}

CGIprocess &CGIprocess::operator=(const CGIprocess &other)
{
	if (this != &other) {
		pid = other.pid;
		clientFd = other.clientFd;
		stdinFd = other.stdinFd;
		stdoutFd = other.stdoutFd;
		inputBuffer = other.inputBuffer;
		inputOffset = other.inputOffset;
		outputBuffer = other.outputBuffer;
		startTime = other.startTime;
		timeoutSeconds = other.timeoutSeconds;
		childExited = other.childExited;
		stdoutClosed = other.stdoutClosed;
		timedOut = other.timedOut;
		exitStatus = other.exitStatus;
	}
	return *this;
}

pid_t CGIprocess::getPid() const
{
    return pid;
}

int CGIprocess::getClientFd() const
{
    return clientFd;
}

int CGIprocess::getStdinFd() const
{
    return stdinFd;
}

int CGIprocess::getStdoutFd() const
{
    return stdoutFd;
}

const std::string &CGIprocess::getInputBuffer() const
{
    return inputBuffer;
}

const std::string &CGIprocess::getOutputBuffer() const
{
    return outputBuffer;
}

size_t CGIprocess::getInputOffset() const
{
    return inputOffset;
}

bool CGIprocess::isChildExited() const
{
    return childExited;
}

bool CGIprocess::isStdoutClosed() const
{
    return stdoutClosed;
}

bool CGIprocess::isTimedOut() const
{
    return timedOut;
}

int CGIprocess::getExitStatus() const
{
    return exitStatus;
}

void CGIprocess::setInputBuffer(const std::string &buffer)
{
    inputBuffer = buffer;
    inputOffset = 0;
}

void CGIprocess::advanceInputOffset(size_t bytes)
{
    if (bytes >= inputBuffer.size() - inputOffset)
        inputOffset = inputBuffer.size();
    else
        inputOffset += bytes;
}

void CGIprocess::appendOutput(const char *data, size_t size)
{
    outputBuffer.append(data, size);
}

void CGIprocess::setChildExited(bool value)
{
    childExited = value;
}

void CGIprocess::setStdoutClosed(bool value)
{
    stdoutClosed = value;
}

void CGIprocess::setTimedOut(bool value)
{
    timedOut = value;
}

void CGIprocess::setExitStatus(int status)
{
    exitStatus = status;
}

void CGIprocess::setStdinFd(int fd)
{
    if (stdinFd != -1 && stdinFd != fd)
        close(stdinFd);

    stdinFd = fd;
}

void CGIprocess::setStdoutFd(int fd)
{
    if (stdoutFd != -1 && stdoutFd != fd)
        close(stdoutFd);

    stdoutFd = fd;
}

void CGIprocess::setClientFd(int fd)
{
    clientFd = fd;
}

void CGIprocess::closeStdin()
{
    if (stdinFd != -1)
    {
        close(stdinFd);
        stdinFd = -1;
    }
}

void CGIprocess::closeStdout()
{
    if (stdoutFd != -1)
    {
        close(stdoutFd);
        stdoutFd = -1;
    }

    stdoutClosed = true;
}

bool CGIprocess::hasTimedOut() const
{
    struct timespec now;

    clock_gettime(CLOCK_MONOTONIC, &now);

    time_t elapsed = now.tv_sec - startTime.tv_sec;

    if (now.tv_nsec < startTime.tv_nsec)
        --elapsed;

    return elapsed >= timeoutSeconds;
}
