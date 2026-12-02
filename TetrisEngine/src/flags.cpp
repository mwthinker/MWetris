#include "flags.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <vector>

#include <argparse/argparse.hpp>
#include <fmt/format.h>

using namespace std::chrono_literals;
using namespace tetris;

namespace {

	constexpr std::array AiWeightNames{
		std::string_view{"landingHeight"},
		std::string_view{"erodedPieces"},
		std::string_view{"rowTransitions"},
		std::string_view{"columnTransitions"},
		std::string_view{"holes"},
		std::string_view{"cumulativeWells"},
		std::string_view{"holeDepth"},
		std::string_view{"fourLineClear"},
		std::string_view{"nonTetrisClear"},
		std::string_view{"tetrisWellDepth"},
		std::string_view{"tetrisReadyCells"},
		std::string_view{"wellObstructions"},
		std::string_view{"topOutRisk"},
	};
	
	float extractArgumentFloat(const std::string& argument) {
		try {
			std::size_t size;
			const float value = std::stof(argument, &size);
			if (size != argument.size() || !std::isfinite(value)) {
				throw std::runtime_error{fmt::format("Argument {} expects a finite number", argument)};
			}
			return value;
		} catch (const std::invalid_argument&) {
			throw std::runtime_error{fmt::format("Argument {} expects a finite number", argument)};
		} catch (const std::out_of_range&) {
			throw std::runtime_error{fmt::format("Argument {} expects a finite number", argument)};
		}
	}

	AiWeights extractAiWeights(const std::vector<std::string>& arguments) {
		AiWeights weights{};
		const std::array values{
			&weights.landingHeight,
			&weights.erodedPieces,
			&weights.rowTransitions,
			&weights.columnTransitions,
			&weights.holes,
			&weights.cumulativeWells,
			&weights.holeDepth,
			&weights.fourLineClear,
			&weights.nonTetrisClear,
			&weights.tetrisWellDepth,
			&weights.tetrisReadyCells,
			&weights.wellObstructions,
			&weights.topOutRisk,
		};
		std::array<bool, AiWeightNames.size()> assigned{};

		for (const std::string_view argument : arguments) {
			const auto separator = argument.find('=');
			if (separator == std::string_view::npos) {
				throw std::runtime_error{fmt::format("AI weight '{}' must use name=value syntax", argument)};
			}

			const auto name = argument.substr(0, separator);
			const auto found = std::ranges::find(AiWeightNames, name);
			if (found == AiWeightNames.end()) {
				throw std::runtime_error{fmt::format("Unknown AI weight '{}'", name)};
			}
			const auto weightIndex = static_cast<std::size_t>(std::distance(AiWeightNames.begin(), found));
			if (assigned[weightIndex]) {
				throw std::runtime_error{fmt::format("AI weight '{}' was provided more than once", name)};
			}
			const auto value = argument.substr(separator + 1);
			if (value.empty()) {
				throw std::runtime_error{fmt::format("AI weight '{}' has no value", name)};
			}
			*values[weightIndex] = extractArgumentFloat(std::string{value});
			assigned[weightIndex] = true;
		}
		return weights;
	}
}

Flags::Flags(const int argc, const char* const argv[])
	: maxNbrBlocks_{std::numeric_limits<int>::max()} {
	argparse::ArgumentParser program{"TetrisEngine", "1.0", argparse::default_arguments::help};
	program.add_description("Simulate a Tetris game using configurable AI weights.");
	program.add_argument("-d", "--delay")
		.help("Delay in milliseconds between turns; default is 0")
		.nargs(1)
		.scan<'i', int>();
	program.add_argument("-D", "--depth")
		.help("AI search depth: 0, 1, or 2; default is 1")
		.nargs(1)
		.scan<'i', int>();
	program.add_argument("-a", "--ai")
		.help("AI weights in name=value form; unspecified weights are zero")
		.nargs(argparse::nargs_pattern::at_least_one);
	program.add_argument("-m", "--max-nbr-blocks")
		.help("Maximum number of turns")
		.nargs(1)
		.scan<'i', int>();
	program.add_argument("-r", "--max-cleared-rows")
		.help("Stop after clearing at least this many rows")
		.nargs(1)
		.scan<'i', int>();
	program.add_argument("-f", "--file-data")
		.help("Read random block data from a file");
	program.add_argument("-s", "--board-size")
		.help("Board width and height, each within [5, 99]")
		.nargs(2)
		.scan<'i', int>();
	program.add_argument("-v", "--verbose")
		.help("Show additional information")
		.flag();
	program.add_argument("-p", "--play")
		.help("Show the board each turn")
		.flag();
	program.add_argument("-o", "--output")
		.help("Output field; repeat to select fields and their order")
		.choices(
			"time",
			"turns",
			"cleared-rows",
			"cleared-rows-1",
			"cleared-rows-2",
			"cleared-rows-3",
			"cleared-rows-4")
		.append();
	program.add_epilog(R"(Available AI weights:
  landingHeight, erodedPieces, rowTransitions, columnTransitions,
  holes, cumulativeWells, holeDepth, fourLineClear, nonTetrisClear,
  tetrisWellDepth, tetrisReadyCells, wellObstructions, topOutRisk

File data contains block numbers 0..6 for I, J, L, O, S, T, Z.

Examples:
  TetrisEngine --play --delay 250
  TetrisEngine --ai landingHeight=-1 holes=-1
  TetrisEngine --play --ai landingHeight=-4.500158825 erodedPieces=3.41812681 rowTransitions=-3.217888286 columnTransitions=-9.348695305 holes=-7.899265427 cumulativeWells=-3.385597224 holeDepth=0
  TetrisEngine --output time --output cleared-rows-4)");

	try {
		program.parse_args(argc, argv);

		if (program.is_used("--delay")) {
			const int delay = program.get<int>("--delay");
			if (delay < 0) {
				throw std::runtime_error{"Delay must be non-negative"};
			}
			delay_ = std::chrono::milliseconds{delay};
		}

		if (program.is_used("--depth")) {
			depth_ = program.get<int>("--depth");
			if (depth_ < 0 || depth_ > 2) {
				throw std::runtime_error{"Depth must be within [0, 2]"};
			}
		}

		if (program.is_used("--max-nbr-blocks")) {
			maxNbrBlocks_ = program.get<int>("--max-nbr-blocks");
			if (maxNbrBlocks_ < 0) {
				throw std::runtime_error{"Maximum number of turns must be non-negative"};
			}
		}
		if (program.is_used("--max-cleared-rows")) {
			maxClearedRows_ = program.get<int>("--max-cleared-rows");
			if (maxClearedRows_ < 0) {
				throw std::runtime_error{"Maximum cleared rows must be non-negative"};
			}
		}

		if (program.is_used("--ai")) {
			ai_ = Ai{extractAiWeights(program.get<std::vector<std::string>>("--ai"))};
		}
		if (program.is_used("--file-data")) {
			randomFilePath_ = program.get<std::string>("--file-data");
			useRandomFile_ = true;
		}
		if (program.is_used("--board-size")) {
			const auto boardSize = program.get<std::vector<int>>("--board-size");
			width_ = boardSize[0];
			height_ = boardSize[1];
			if (width_ < 5 || width_ > 99) {
				throw std::runtime_error{fmt::format("Board width {} must be within [5, 99]", width_)};
			}
			if (height_ < 5 || height_ > 99) {
				throw std::runtime_error{fmt::format("Board height {} must be within [5, 99]", height_)};
			}
		}
		verbose_ = program.get<bool>("--verbose");
		play_ = program.get<bool>("--play");

		if (program.is_used("--output")) {
			for (const auto& output : program.get<std::vector<std::string>>("--output")) {
				outputOrder_.push(output);
			}
		} else {
			outputOrder_.push("time");
			outputOrder_.push("turns");
			outputOrder_.push("cleared-rows-1");
			outputOrder_.push("cleared-rows-2");
			outputOrder_.push("cleared-rows-3");
			outputOrder_.push("cleared-rows-4");
		}
	} catch (const std::exception& error) {
		std::ostringstream message;
		message << "Error: " << error.what() << "\n\n" << program;
		throw std::runtime_error{message.str()};
	}
}
