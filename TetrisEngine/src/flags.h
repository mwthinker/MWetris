#ifndef FLAGS_H
#define FLAGS_H

#include <tetris/ai.h>

#include <chrono>
#include <limits>
#include <queue>
#include <string>

class Flags {
public:
	Flags() = default;

	Flags(const int argc, const char* const argv[]);

	int maxNbrBlocks_ = std::numeric_limits<int>::max();
	int maxClearedRows_ = std::numeric_limits<int>::max();
	tetris::Ai ai_;
	std::string randomFilePath_;
	std::queue<std::string> outputOrder_;
	
	std::chrono::milliseconds delay_{0};
	bool play_ = false;
	bool useRandomFile_ = false;
	int width_ = 10;
	int height_ = 24;
	bool verbose_ = false;
	int depth_ = 1;
};

#endif
