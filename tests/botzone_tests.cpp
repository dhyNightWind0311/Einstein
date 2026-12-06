#include "protocol.h"
#include "einstein/rules.h"

#include <json/json.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
using namespace einstein;

void require(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}

bool isJsonInt(const Json::Value& value) {
    return (value.type() == Json::intValue || value.type() == Json::uintValue) && value.isInt();
}

Json::Value parse(std::istream& in) {
    Json::CharReaderBuilder reader;
    reader["failIfExtra"] = true;
    Json::Value value;
    std::string error;
    if (!Json::parseFromStream(reader, in, &value, &error)) throw std::runtime_error(error);
    return value;
}

Json::Value fixture(const std::filesystem::path& dir, const char* name) {
    std::ifstream file(dir / name);
    require(file.is_open(), std::string("Cannot open fixture: ") + name);
    return parse(file);
}

std::string line(const Json::Value& request) {
    Json::StreamWriterBuilder writer;
    writer["indentation"] = "";
    return Json::writeString(writer, request) + '\n';
}

Json::Value responseFor(const Json::Value& request) {
    std::istringstream input(line(request));
    std::ostringstream output, errors;
    const int status = botzone::handleRequest(input, output, errors);
    require(status == 0 && errors.str().empty(), "Valid request failed: " + errors.str());
    const std::string text = output.str();
    require(!text.empty() && text.back() == '\n' && text.find('\n') == text.size() - 1,
            "Expected one newline-terminated JSON response");
    std::istringstream response(text);
    return parse(response);
}

void expectRejection(const std::string& text, const char* label) {
    std::istringstream input(text);
    std::ostringstream output, errors;
    const int status = botzone::handleRequest(input, output, errors);
    require(status != 0 && output.str().empty() && !errors.str().empty(),
            std::string("Expected failure with diagnostic only: ") + label);
}

void testLayouts(Json::Value red) {
    Json::Value blue = red;
    blue["color"] = 1;
    for (auto& square : blue["region"]) {
        for (auto& coord : square) coord = boardSize - 1 - coord.asInt();
    }
    for (const auto& request : {red, blue}) {
        const auto reply = responseFor(request);
        const auto& numbers = reply["layout"];
        require(reply.isObject() && reply.size() == 1 && numbers.isArray() && numbers.size() == 6,
                "Expected a six-piece layout");
        Layout layout{};
        for (Json::ArrayIndex i = 0; i < numbers.size(); ++i) {
            require(isJsonInt(numbers[i]), "Layout number must be an integer");
            layout[i] = numbers[i].asInt();
        }
        require(std::is_permutation(layout.begin(), layout.end(), orderedLayout.begin()),
                "Layout must contain each number exactly once");
    }
    red["color"] = "0";
    expectRejection(line(red), "string color");
    blue["color"] = 0;
    expectRejection(line(blue), "blue region for red player");
}

Move verifyValidMoveReply(const Json::Value& request, const Json::Value& reply) {
    require(reply.isObject() && reply.size() == 4, "Expected four move coordinates");
    for (const char* field : {"x0", "y0", "x1", "y1"}) {
        const auto& coordinate = reply[field];
        require(isJsonInt(coordinate), std::string("Expected integer coordinate: ") + field);
    }
    const Move move{{reply["y0"].asInt(), reply["x0"].asInt()},
                    {reply["y1"].asInt(), reply["x1"].asInt()}};
    GameState game;
    game.turn = request["color"].asInt() == 0 ? Color::Red : Color::Blue;
    game.phase = Phase::NeedMove;
    game.dice = request["dice"].asInt();
    for (int row = 0; row < boardSize; ++row) {
        for (int col = 0; col < boardSize; ++col) {
            const int code = request["board"][row][col].asInt();
            if (code > 0) game.board[row][col] = Piece{Color::Red, code};
            if (code < 0) game.board[row][col] = Piece{Color::Blue, -code};
        }
    }
    if (const auto error = validateMove(game, move)) throw std::runtime_error(*error);
    return move;
}

Move checkedMove(const Json::Value& request) {
    return verifyValidMoveReply(request, responseFor(request));
}

void verifyLayoutReply(const Json::Value& reply) {
    const auto& numbers = reply["layout"];
    require(reply.isObject() && reply.size() == 1 && numbers.isArray() && numbers.size() == 6,
            "Expected a six-piece layout");
    Layout layout{};
    for (Json::ArrayIndex i = 0; i < numbers.size(); ++i) {
        require(isJsonInt(numbers[i]), "Layout number must be an integer");
        layout[i] = numbers[i].asInt();
    }
    require(std::is_permutation(layout.begin(), layout.end(), orderedLayout.begin()),
            "Layout must contain each number exactly once");
}

void testWrappedBotzoneProtocol(const Json::Value& layoutReq, const Json::Value& openingMoveReq) {
    Json::Value wrappedLayout;
    wrappedLayout["requests"].append(layoutReq);
    wrappedLayout["responses"] = Json::Value(Json::arrayValue);
    const auto layoutReply = responseFor(wrappedLayout);
    require(layoutReply.isObject() && layoutReply.size() == 1 && layoutReply.isMember("response"),
            "Wrapped layout reply must contain only response");
    verifyLayoutReply(layoutReply["response"]);

    Json::Value wrappedMove;
    wrappedMove["requests"].append(layoutReq);
    wrappedMove["requests"].append(openingMoveReq);
    Json::Value prevLayout;
    for (int number : orderedLayout) prevLayout["layout"].append(number);
    wrappedMove["responses"].append(prevLayout);
    const auto moveReply = responseFor(wrappedMove);
    require(moveReply.isObject() && moveReply.size() == 1 && moveReply.isMember("response"),
            "Wrapped move reply must contain only response");
    const Move opening = verifyValidMoveReply(openingMoveReq, moveReply["response"]);
    require(opening.from.y == 0 && opening.from.x == 1, "Wrapped opening roll 2 must move R2");

    Json::StreamWriterBuilder writer;
    writer["indentation"] = "";
    Json::Value stringWrapped;
    stringWrapped["requests"].append(Json::writeString(writer, openingMoveReq));
    const auto stringReply = responseFor(stringWrapped);
    require(stringReply.isObject() && stringReply.size() == 1 && stringReply.isMember("response"),
            "String-wrapped move reply must contain only response");
    const Move stringOpening = verifyValidMoveReply(openingMoveReq, stringReply["response"]);
    require(stringOpening.from.y == 0 && stringOpening.from.x == 1,
            "String-wrapped opening roll 2 must move R2");

    expectRejection("{\"requests\":[]}\n", "empty wrapped requests");
    expectRejection("{\"requests\":\"bad\"}\n", "non-array wrapped requests");
    expectRejection("{\"requests\":[\"{\"]}\n", "malformed inner JSON string");
    expectRejection("{\"requests\":[123]}\n", "non-object wrapped request entry");
}

void testMoves(const std::filesystem::path& dir, const Json::Value& opening) {
    const Move first = checkedMove(opening);
    require(first.from.y == 0 && first.from.x == 1, "Opening roll 2 must move R2");

    const auto split = fixture(dir, "botzone_move_blue_split.json");
    const Move blue = checkedMove(split);
    const int piece = split["board"][blue.from.y][blue.from.x].asInt();
    require(piece == -3 || piece == -6, "Blue roll 4 must move B3 or B6");

    const Move redWin = checkedMove(fixture(dir, "botzone_move_win_in_one.json"));
    require(redWin.to.x == 4 && redWin.to.y == 4, "Red should take the winning corner");
    const Move blueWin = checkedMove(fixture(dir, "botzone_move_blue_win_in_one.json"));
    require(blueWin.to.x == 0 && blueWin.to.y == 0, "Blue should take the winning corner");

    // R2 on the right edge can only move down, from [2,4] to [3,4].
    auto edge = opening;
    for (auto& row : edge["board"]) {
        for (auto& cell : row) cell = 0;
    }
    edge["board"][2][4] = 2;
    edge["board"][3][1] = -4;
    const Move forced = checkedMove(edge);
    require(forced.from.y == 2 && forced.from.x == 4 && forced.to.y == 3 && forced.to.x == 4,
            "Forced edge move must use row then column at both ends");
}

void testInvalidMoves(const Json::Value& opening) {
    expectRejection("{\n", "malformed JSON");
    auto request = opening;
    request.removeMember("board");
    expectRejection(line(request), "missing board");
    request = opening;
    request["dice"] = 0;
    expectRejection(line(request), "zero roll");
    request = opening;
    request["board"][0][1] = 1;
    expectRejection(line(request), "duplicate red piece");
}
}  // namespace

int main(int argc, char** argv) {
    try {
        require(argc == 2, "Usage: botzone_tests <fixture directory>");
        const std::filesystem::path dir(argv[1]);
        const auto layoutReq = fixture(dir, "botzone_layout.json");
        testLayouts(layoutReq);
        const auto opening = fixture(dir, "botzone_move_red_first.json");
        testMoves(dir, opening);
        testInvalidMoves(opening);
        testWrappedBotzoneProtocol(layoutReq, opening);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
