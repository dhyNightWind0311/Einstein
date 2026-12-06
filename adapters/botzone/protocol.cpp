#include "protocol.h"
#include "einstein/rules.h"
#include "einstein/ai.h"

#ifdef _BOTZONE_ONLINE
#include "jsoncpp/json.h"
#elif __has_include("jsoncpp/json.h")
#include "jsoncpp/json.h"
#else
#include <json/json.h>
#endif

#include <iostream>
#include <sstream>
#include <string>
#include <array>
#include <optional>
#include <random>


namespace einstein::botzone {

namespace {

bool parseJsonObject(const std::string& text, Json::Value& out) {
#ifdef _BOTZONE_ONLINE
    Json::Reader reader;
    return reader.parse(text, out, false) && out.isObject();
#else
    Json::CharReaderBuilder reader;
    reader["failIfExtra"] = true;
    std::istringstream message(text);
    std::string reason;
    return Json::parseFromStream(reader, message, &out, &reason) && out.isObject();
#endif
}

std::string writeCompactJson(const Json::Value& value) {
#ifdef _BOTZONE_ONLINE
    Json::FastWriter writer;
    std::string text = writer.write(value);
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
        text.pop_back();
    }
    return text;
#else
    Json::StreamWriterBuilder writer;
    writer["indentation"] = "";
    return Json::writeString(writer, value);
#endif
}

std::optional<int> readJsonInt(const Json::Value& value) {
    const auto type = value.type();
    if (type != Json::intValue && type != Json::uintValue) {
        return std::nullopt;
    }
    if (!value.isInt()) return std::nullopt;
    return value.asInt();
}

std::optional<Color> parseColor(const Json::Value& value) {
    const auto number = readJsonInt(value);
    if (number == 0) return Color::Red;
    if (number == 1) return Color::Blue;
    return std::nullopt;
}

bool validateLayoutRequest(const Json::Value& request, Color& outColor, std::string& err) {
    const auto color = parseColor(request["color"]);
    if (!color) {
        err = "layout.color must be integer 0 or 1";
        return false;
    }
    using Region = std::array<std::array<int, 2>, 6>;
    static constexpr Region redRegion{{
        {0, 0}, {0, 1}, {0, 2}, {1, 0}, {1, 1}, {2, 0}
    }};
    static constexpr Region blueRegion{{
        {4, 4}, {4, 3}, {4, 2}, {3, 4}, {3, 3}, {2, 4}
    }};

    const auto& expected = (*color == Color::Red) ? redRegion : blueRegion;
    const auto& region = request["region"];
    if (!region.isArray() || region.size() != expected.size()) {
        err = "layout.region must contain six squares";
        return false;
    }

    for (Json::ArrayIndex i = 0; i < region.size(); i++) {
        const auto& square = region[i];
        if (!square.isArray() || square.size() != 2) {
            err = "Each layout square must be [row, col]";
            return false;
        }
        const auto row = readJsonInt(square[0]);
        const auto col = readJsonInt(square[1]);
        if (row != expected[i][0] || col != expected[i][1]) {
            err = "Unexpected layout square at index " + std::to_string(i);
            return false;
        }
    }
    outColor = *color;
    return true;
}

std::optional<GameState> decodeMoveRequest(const Json::Value& request, std::string& err) {
    const auto color = parseColor(request["color"]);
    if (!color) {
        err = "move.color must be integer 0 or 1";
        return std::nullopt;
    }
    const auto dice = readJsonInt(request["dice"]);
    if (!dice || *dice < 1 || *dice > 6) {
        err = "move.dice must be integer from 1 to 6";
        return std::nullopt;
    }
    const auto& board = request["board"];
    if (!board.isArray() || board.size() != boardSize) {
        err = "move.board must contain 5 rows";
        return std::nullopt;
    }

    GameState state{};
    std::array<bool, 7> redSeen{}, blueSeen{};
    bool hasMover = false;

    for (Json::ArrayIndex row = 0; row < boardSize; row++) {
        const auto& cells = board[row];
        if (!cells.isArray() || cells.size() != boardSize) {
            err = "Each move.board row must contain 5 cells";
            return std::nullopt;
        }

        for (Json::ArrayIndex col = 0; col < boardSize; col++) {
            const auto code = readJsonInt(cells[col]);
            if (!code || *code < -6 || *code > 6) {
                err = "Invalid piece at board[" + std::to_string(row) + "][" + std::to_string(col) + "]";
                return std::nullopt;
            }
            if (*code == 0) continue;

            const Color side = (*code > 0 ? Color::Red : Color::Blue);
            const int number = (*code > 0 ? *code : -*code);

            auto& seen = (side == Color::Red ? redSeen : blueSeen);
            if (seen[number]) {
                err = "Duplicate piece number for the same color";
                return std::nullopt;
            }
            seen[number] = true;
            state.board[row][col] = Piece{side, number};
            if (side == *color) hasMover = true;
        }
    }
    if (!hasMover) {
        err = "Side to move has no pieces";
        return std::nullopt;
    }
    state.turn = *color;
    state.phase = Phase::NeedMove;
    state.dice = *dice;
    return state;
}

std::optional<Move> selectSafeBotzoneMove(const GameState& state, std::mt19937& aiEngine, std::string& err) {
    err.clear();
    const auto legal = generateLegalMoves(state);
    if (legal.empty()) {
        err = "No legal move for the current side and dice";
        return std::nullopt;
    }
    const Move fallback = legal.front();
    const auto chosen = chooseMove(state, makeBotzoneAiConfig(), aiEngine);
    if (!chosen) {
        err = "AI returned no move; using a legal fallback";
        return fallback;
    }
    if (const auto problem = validateMove(state, *chosen)) {
        err = "AI returned an invalid move; using a legal fallback: " + *problem;
        return fallback;
    }
    return chosen;
}


}  // namespace


int handleRequest(std::istream& input, std::ostream& output, std::ostream& errors) {
    std::string line;
    if (!std::getline(input, line)) {
        errors << "Expected one JSON request\n";
        return 1;
    }

    Json::Value root;
    if (!parseJsonObject(line, root)) {
        errors << "Invalid JSON request\n";
        return 1;
    }

    const bool wrapped = root.isMember("requests");
    Json::Value unwrappedRequest;
    if (wrapped) {
        const Json::Value& requests = root["requests"];
        if (!requests.isArray() || requests.empty()) {
            errors << "Wrapped Botzone request requires a non-empty requests array\n";
            return 1;
        }
        const Json::Value& latest = requests[requests.size() - 1];
        if (latest.isString()) {
            if (!parseJsonObject(latest.asString(), unwrappedRequest)) {
                errors << "Invalid JSON string in requests\n";
                return 1;
            }
        } else if (latest.isObject()) {
            unwrappedRequest = latest;
        } else {
            errors << "Latest request entry must be a JSON object or string\n";
            return 1;
        }
    }
    const Json::Value& request = wrapped ? unwrappedRequest : root;

    std::string reason;
    const auto& phase = request["phase"];
    Json::Value response;
    if (phase == "layout") {
        Color color;
        if (!validateLayoutRequest(request, color, reason)) {
            errors << reason << '\n';
            return 1;
        }
        std::mt19937 layoutEngine{std::random_device{}()};
        const Layout layout = chooseAiLayout(Difficulty::Hard, layoutEngine);
        for (int number : layout) {
            response["layout"].append(number);
        }
    } else if (phase == "move") {
        const auto state = decodeMoveRequest(request, reason);
        if (!state) {
            errors << reason << "\n";
            return 1;
        }
        std::mt19937 aiEngine{std::random_device{}()};
        const auto move = selectSafeBotzoneMove(*state, aiEngine, reason);
        if (!reason.empty()) {
            errors << reason << '\n';
        }
        if (!move) return 1;
        response["x0"] = move->from.y;
        response["y0"] = move->from.x;
        response["x1"] = move->to.y;
        response["y1"] = move->to.x;
    } else {
        errors << "Expected phase layout or move\n";
        return 1;
    }

    Json::Value finalOutput;
    if (wrapped) {
        finalOutput["response"] = response;
    } else {
        finalOutput = response;
    }

    output << writeCompactJson(finalOutput) << '\n';
    output.flush();
    return output ? 0 : 1;
}

}  // namespace einstein::botzone
