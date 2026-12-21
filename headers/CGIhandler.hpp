
#pragma once

/* LibC includes */
#include <vector>
#include <string>

/* HPP headers */
#include "Request.hpp"
#include "Response.hpp"
#include "Config.hpp"
#include "CGIprocess.hpp"

class CGIhandler {
	private:
		std::vector<std::string> env;

		void buildEnv(const Request &request, const Config &config);

	public:
		CGIhandler();
		~CGIhandler();
		CGIhandler(const CGIhandler&);
		CGIhandler& operator=(const CGIhandler&);

		CGIprocess *startCGI(
			const Request &request,
			const Config &config,
			int clientFd
		);

		Response parseCGIoutput(
			const std::string &cgiOutput
		);
};
