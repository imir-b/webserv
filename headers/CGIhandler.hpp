#pragma once

#include "Request.hpp"
#include "Response.hpp"
#include "Config.hpp"

using namespace std;

class CGIhandler {
	private:
		vector<string> env;

		void buildEnv(const Request &request, const Config &config);
		Response parseCGIoutput(Response &response, string &cgiOutput);

	public:
		CGIhandler();
		~CGIhandler();

		Response handleCGI(const Request &request, Response &response, const Config &config);

};
