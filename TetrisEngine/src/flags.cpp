#include "flags.h"
#include "flagsexception.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <limits>
#include <sstream>
#include <string_view>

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
	};
	
	int extractArgumentPositiveInteger(std::string str) {
		try {
			std::size_t size;
			int positiveNbr = std::stoi(str, &size);
			if (positiveNbr < 0 || size != str.size()) {
				throw FlagsException{fmt::format("Argument {} expects a positive integer\n", str)};
			}
			return positiveNbr;
		} catch (std::invalid_argument) {
			throw FlagsException{fmt::format("Argument {} expects a positive integer\n", str)};
		}
	}

	float extractArgumentFloat(const std::string& argument) {
		try {
			std::size_t size;
			const float value = std::stof(argument, &size);
			if (size != argument.size() || !std::isfinite(value)) {
				throw FlagsException{fmt::format("Argument {} expects a finite number\n", argument)};
			}
			return value;
		} catch (const std::invalid_argument&) {
			throw FlagsException{fmt::format("Argument {} expects a finite number\n", argument)};
		} catch (const std::out_of_range&) {
			throw FlagsException{fmt::format("Argument {} expects a finite number\n", argument)};
		}
	}

	AiWeights extractAiWeights(int& index, const int argc, const char* const argv[]) {
		AiWeights weights{};
		const std::array values{
			&weights.landingHeight,
			&weights.erodedPieces,
			&weights.rowTransitions,
			&weights.columnTransitions,
			&weights.holes,
			&weights.cumulativeWells,
			&weights.holeDepth,
		};
		std::array<bool, 7> assigned{};
		bool foundAssignment = false;

		while (index + 1 < argc) {
			const std::string_view argument{argv[index + 1]};
			const auto separator = argument.find('=');
			if (separator == std::string_view::npos) {
				if (!argument.starts_with('-')) {
					throw FlagsException{fmt::format("AI weight '{}' must use name=value syntax\n", argument)};
				}
				break;
			}

			const auto name = argument.substr(0, separator);
			const auto found = std::ranges::find(AiWeightNames, name);
			if (found == AiWeightNames.end()) {
				throw FlagsException{fmt::format("Unknown AI weight '{}'\n", name)};
			}
			const auto weightIndex = static_cast<std::size_t>(std::distance(AiWeightNames.begin(), found));
			if (assigned[weightIndex]) {
				throw FlagsException{fmt::format("AI weight '{}' was provided more than once\n", name)};
			}
			const auto value = argument.substr(separator + 1);
			if (value.empty()) {
				throw FlagsException{fmt::format("AI weight '{}' has no value\n", name)};
			}
			*values[weightIndex] = extractArgumentFloat(std::string{value});
			assigned[weightIndex] = true;
			foundAssignment = true;
			++index;
		}

		if (!foundAssignment) {
			throw FlagsException{"Expected at least one name=value assignment after --ai\n"};
		}
		return weights;
	}
}

Flags::Flags()
	: Flags{0, nullptr} {
}

Flags::Flags(const int argc, const char* const argv[])
	: programName_("TetrisEngine")
	, maxNbrBlocks_{std::numeric_limits<int>::max()} {

	for (int i = 0; i < argc; ++i) {
		std::string arg = argv[i];
		if (arg == "-h" || arg == "--help") {
			printHelp_ = true;
			return;
		} else if (arg == "-d" || arg == "--delay") {
			if (i + 1 < argc) {
				delay_ = std::chrono::milliseconds{extractArgumentPositiveInteger(argv[i + 1])};
				++i;
			} else {
				throw FlagsException{fmt::format("Missing argument after {} flag\n", arg)};
			}
		} else if (arg == "-D" || arg == "--depth") {
			if (i + 1 < argc) {
				depth_ = extractArgumentPositiveInteger(argv[i + 1]);
				++i;
			} else {
				throw FlagsException{fmt::format("Missing argument after {} flag\n", arg)};
			}
		} else if (arg == "-a" || arg == "--ai") {
			ai_ = Ai{extractAiWeights(i, argc, argv)};
		} else if (arg == "-m" || arg == "--max-nbr-blocks") {
			if (i + 1 < argc) {
				maxNbrBlocks_ = extractArgumentPositiveInteger(argv[i + 1]);
				++i;
			} else {
				throw FlagsException{fmt::format("Missing argument after {} flag\n", arg)};
			}
		} else if (arg == "-f" || arg == "--file-data") {
			if (i + 1 < argc) {
				randomFilePath_ = argv[i + 1];
				useRandomFile_ = true;
				++i;
			} else {
				throw FlagsException{fmt::format("Missing argument after {} flag\n", arg)};
			}
		} else if (arg == "-s" || arg == "--board-size") {
			if (i + 2 < argc) {
				std::stringstream stream;
				stream << argv[i + 1];
				stream << argv[i + 2];
				stream >> width_;
				stream >> height_;
				i += 2;
				if (width_ < 5 || width_ > 99) {
					throw FlagsException{fmt::format("Argument with flag {}, width {} must be within [5, 99]\n", arg, width_)};
				}
				if (height_ < 5 || height_ > 99) {
					throw FlagsException{fmt::format("Argument with flag {}, height {} must be within [5, 99]\n", arg, width_)};
				}
			} else {
				throw FlagsException{fmt::format("Missing argument after {} flag\n", arg)};
			}
		} else if (arg == "-v" || arg == "--verbose") {
			verbose_ = true;
		} else if (arg == "-p" || arg == "--play") {
			play_ = true;
		} else if (arg == "-T" || arg == "--time-output") {
			outputOrder_.push("-T");
		} else if (arg == "-t" || arg == "--turn-output") {
			outputOrder_.push("-t");
		} else if (arg == "-c" || arg == "--cleared-rows") {
			outputOrder_.push("-c");
		} else if (arg == "-c1" || arg == "--cleared-rows-1") {
			outputOrder_.push("-c1");
		} else if (arg == "-c2" || arg == "--cleared-rows-2") {
			outputOrder_.push("-c2");
		} else if (arg == "-c3" || arg == "--cleared-rows-3") {
			outputOrder_.push("-c3");
		} else if (arg == "-c4" || arg == "--cleared-rows-4") {
			outputOrder_.push("-c4");
		}
	}
	// Add all output options if no option i choosen.
	if (outputOrder_.empty()) {
		outputOrder_.push("-T");
		outputOrder_.push("-t");
		outputOrder_.push("-c1");
		outputOrder_.push("-c2");
		outputOrder_.push("-c3");
		outputOrder_.push("-c4");
	}
}

void Flags::printHelpFunction() const {
	fmt::print(R"help(Usage: {0}
	Simulate a Tetris game using configurable AI weights.
	{0} -d <DELAY>
	{0} --ai landingHeight=-1 holes=-1 cumulativeWells=-0.2 holeDepth=-1
	{0} -D <DEPTH>
	{0} -m <MAX_TURNS>
	{0} -f <FILE>
	{0} -s <WIDTH> <HEIGHT>

	Available AI weights:
)help", programName_);
	for (const auto name : AiWeightNames) {
		fmt::println("\t\t{}", name);
	}
	fmt::print(R"help(
	If using the -f flag, the file must contain block numbers separated by spaces.
	Other characters are ignored.
	Block types:
	I = 0
	J = 1
	L = 2
	O = 3
	S = 4
	T = 5
	Z = 6
	Example file contents: "0 2 0 7 1 3".
	The simulation returns to the start after reaching the end of the file.

Options:
	-h  --help                 show this help
	-d  --delay                delay in milliseconds between each turn
	-a  --ai                   define AI weights as name=value; unspecified weights are zero
	-D  --depth                AI search depth (0, 1, or 2); default is 1
	-m  --max-nbr-blocks       define the maximum number of turns
	-f  --file-data            use random data from a file
	-s  --board-size           define the board size
	-v  --verbose              show additional information
	-p  --play                 show the board each turn

	Output order:
	-T  --time-output          print elapsed time
	-t  --turn-output          print the number of turns
	-c  --cleared-rows         print cleared rows
	-c1 --cleared-rows-1       print single-row clears
	-c2 --cleared-rows-2       print double-row clears
	-c3 --cleared-rows-3       print triple-row clears
	-c4 --cleared-rows-4       print four-row clears

Examples:
	Show the default result:
	{0}

	Show the board each turn with a 250 ms delay:
	{0} --play --delay 250

	Print elapsed time and four-row clears:
	{0} --time-output --cleared-rows-4
)help", programName_);
}
