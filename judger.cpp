#include "jsoncpp/json.h"
#include <chrono>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <iostream>
#include <string>
#include <vector>
using namespace std;

// ================= EinStein würfelt nicht! 爱因斯坦棋裁判 =================
// 玩家 0：红方，左上出发，向右/下/右下移动，目标角 (4,4)。
// 玩家 1：蓝方，右下出发，向左/上/左上移动，目标角 (0,0)。
// 正数表示红方 1..6，负数表示蓝方 1..6，0 表示空格。
//
// Botzone 日志：
//   log[0]：裁判同时请求玩家 0、1 布局。
//   log[1]：双方同时返回布局。
//   log[2]：裁判请求红方第一步。
//   log[3]：红方走子；以后裁判/玩家输出交替出现。
//
// 布局 response：{"code":0..719}，或 {"layout":[六个不同的 1..6]}。
// 走子 response：{"x0":起点行,"y0":起点列,"x1":终点行,"y1":终点列}。
// 每一步使用的骰子保存在前一条裁判 request 中，重放时直接读取，不使用 initdata。

const int N = 5;
const int RED = 0;
const int BLUE = 1;
const int EMPTY = 0;

const int RED_REGION[6][2] = {
    {0, 0}, {0, 1}, {0, 2}, {1, 0}, {1, 1}, {2, 0}};
const int BLUE_REGION[6][2] = {
    {4, 4}, {4, 3}, {4, 2}, {3, 4}, {3, 3}, {2, 4}};

int board[N][N];

bool inBoard(int row, int col) {
    return row >= 0 && row < N && col >= 0 && col < N;
}

int colorOf(int piece) {
    if (piece > 0) return RED;
    if (piece < 0) return BLUE;
    return -1;
}

int numberOf(int piece) {
    return piece >= 0 ? piece : -piece;
}

bool decodeLayout(int code, int permutation[6]) {
    if (code < 0 || code >= 720) return false;
    const int factorial[6] = {120, 24, 6, 2, 1, 1};
    int available[6] = {1, 2, 3, 4, 5, 6};
    int count = 6;

    for (int index = 0; index < 6; ++index) {
        int selected = code / factorial[index];
        code %= factorial[index];
        if (selected < 0 || selected >= count) return false;
        permutation[index] = available[selected];
        for (int move = selected; move + 1 < count; ++move)
            available[move] = available[move + 1];
        --count;
    }
    return true;
}

int encodeLayout(const int permutation[6]) {
    const int factorial[6] = {120, 24, 6, 2, 1, 1};
    int available[6] = {1, 2, 3, 4, 5, 6};
    int count = 6;
    int code = 0;

    for (int index = 0; index < 6; ++index) {
        int selected = 0;
        while (selected < count && available[selected] != permutation[index])
            ++selected;
        if (selected == count) return -1;
        code += selected * factorial[index];
        for (int move = selected; move + 1 < count; ++move)
            available[move] = available[move + 1];
        --count;
    }
    return code;
}

void placeLayout(int color, const int permutation[6]) {
    const int (*region)[2] = color == RED ? RED_REGION : BLUE_REGION;
    int sign = color == RED ? 1 : -1;
    for (int index = 0; index < 6; ++index)
        board[region[index][0]][region[index][1]] = sign * permutation[index];
}

bool parseObject(const Json::Value &value, Json::Reader &reader, Json::Value &object) {
    if (value.isObject()) {
        object = value;
        return true;
    }
    if (value.isString() && reader.parse(value.asString(), object))
        return object.isObject();
    return false;
}

bool readResponse(const Json::Value &frame, const string &playerKey,
                  Json::Reader &reader, Json::Value &response) {
    if (!frame.isObject() || !frame[playerKey].isObject()) return false;
    const Json::Value &player = frame[playerKey];
    if (player.isMember("response"))
        return parseObject(player["response"], reader, response);
    if (player.isMember("content"))
        return parseObject(player["content"], reader, response);
    return false;
}

bool readLayout(const Json::Value &frame, const string &playerKey,
                Json::Reader &reader, int permutation[6]) {
    Json::Value response;
    if (!readResponse(frame, playerKey, reader, response)) return false;

    if (response["code"].isInt() || response["code"].isUInt())
        return decodeLayout(response["code"].asInt(), permutation);

    const Json::Value &layout = response["layout"];
    if (!layout.isArray() || layout.size() != 6) return false;
    bool used[7] = {false, false, false, false, false, false, false};
    for (int index = 0; index < 6; ++index) {
        if (!layout[index].isInt()) return false;
        int number = layout[index].asInt();
        if (number < 1 || number > 6 || used[number]) return false;
        used[number] = true;
        permutation[index] = number;
    }
    return true;
}

bool findPiece(int color, int number, int &row, int &col) {
    for (int currentRow = 0; currentRow < N; ++currentRow)
        for (int currentCol = 0; currentCol < N; ++currentCol) {
            int piece = board[currentRow][currentCol];
            if (piece != EMPTY && colorOf(piece) == color && numberOf(piece) == number) {
                row = currentRow;
                col = currentCol;
                return true;
            }
        }
    return false;
}

vector<int> allowedNumbers(int color, int dice) {
    vector<int> result;
    int row, col;
    if (findPiece(color, dice, row, col)) {
        result.push_back(dice);
        return result;
    }

    for (int number = dice - 1; number >= 1; --number)
        if (findPiece(color, number, row, col)) {
            result.push_back(number);
            break;
        }
    for (int number = dice + 1; number <= 6; ++number)
        if (findPiece(color, number, row, col)) {
            result.push_back(number);
            break;
        }
    return result;
}

bool numberAllowed(int color, int dice, int number) {
    vector<int> allowed = allowedNumbers(color, dice);
    for (size_t index = 0; index < allowed.size(); ++index)
        if (allowed[index] == number) return true;
    return false;
}

bool applyMove(int color, int dice, int x0, int y0, int x1, int y1) {
    if (!inBoard(x0, y0) || !inBoard(x1, y1)) return false;
    int piece = board[x0][y0];
    if (piece == EMPTY || colorOf(piece) != color) return false;
    if (!numberAllowed(color, dice, numberOf(piece))) return false;

    int rowStep = x1 - x0;
    int colStep = y1 - y0;
    bool validDirection;
    if (color == RED)
        validDirection = (rowStep == 0 && colStep == 1) ||
                         (rowStep == 1 && colStep == 0) ||
                         (rowStep == 1 && colStep == 1);
    else
        validDirection = (rowStep == 0 && colStep == -1) ||
                         (rowStep == -1 && colStep == 0) ||
                         (rowStep == -1 && colStep == -1);
    if (!validDirection) return false;

    board[x0][y0] = EMPTY;
    board[x1][y1] = piece; // 目标上的敌方或己方棋子均被吃掉。
    return true;
}

int countPieces(int color) {
    int count = 0;
    for (int row = 0; row < N; ++row)
        for (int col = 0; col < N; ++col)
            if (board[row][col] != EMPTY && colorOf(board[row][col]) == color)
                ++count;
    return count;
}

bool hasWon(int color) {
    if (color == RED && board[N - 1][N - 1] > 0) return true;
    if (color == BLUE && board[0][0] < 0) return true;
    return countPieces(color == RED ? BLUE : RED) == 0;
}

int rollDice() {
    uint64_t value = (uint64_t)chrono::high_resolution_clock::now().time_since_epoch().count();
    value ^= (uint64_t)clock() << 32;
    value ^= (uint64_t)(uintptr_t)&value;
    value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9ull;
    value = (value ^ (value >> 27)) * 0x94D049BB133111EBull;
    value ^= value >> 31;
    return (int)(value % 6) + 1;
}

int readDice(const Json::Value &judgeFrame, const string &playerKey) {
    const Json::Value &dice = judgeFrame["output"]["content"][playerKey]["dice"];
    if (!dice.isInt()) return 0;
    int value = dice.asInt();
    return value >= 1 && value <= 6 ? value : 0;
}

void writeBoard(Json::Value &request) {
    for (int row = 0; row < N; ++row)
        for (int col = 0; col < N; ++col)
            request["board"][row][col] = board[row][col];
}

void writeLayoutRequest(Json::Value &content, const string &playerKey, int color) {
    Json::Value &request = content[playerKey];
    request["phase"] = "layout";
    request["color"] = color;
    const int (*region)[2] = color == RED ? RED_REGION : BLUE_REGION;
    for (int index = 0; index < 6; ++index) {
        request["region"][index][0] = region[index][0];
        request["region"][index][1] = region[index][1];
    }
}

void writeMoveRequest(Json::Value &content, int color, int dice,
                      int redCode, int blueCode,
                      int lastX0, int lastY0, int lastX1, int lastY1) {
    string playerKey = color == RED ? "0" : "1";
    Json::Value &request = content[playerKey];
    request["phase"] = "move";
    request["color"] = color;
    request["dice"] = dice;
    request["red_code"] = redCode;
    request["blue_code"] = blueCode;
    request["opp_code"] = color == RED ? blueCode : redCode;
    request["lastx0"] = lastX0;
    request["lasty0"] = lastY0;
    request["lastx1"] = lastX1;
    request["lasty1"] = lastY1;
    writeBoard(request);
}

void writeInitialDisplay(Json::Value &display,
                         const int redLayout[6], const int blueLayout[6]) {
    display["action"] = "INIT";
    for (int index = 0; index < 6; ++index) {
        display["red_layout"][index] = redLayout[index];
        display["blue_layout"][index] = blueLayout[index];
        display["red_region"][index][0] = RED_REGION[index][0];
        display["red_region"][index][1] = RED_REGION[index][1];
        display["blue_region"][index][0] = BLUE_REGION[index][0];
        display["blue_region"][index][1] = BLUE_REGION[index][1];
    }
}

void finishInvalid(Json::Value &output, int loser, const string &error) {
    int winner = loser == RED ? BLUE : RED;
    output["command"] = "finish";
    output["display"]["err"] = error;
    output["display"]["winner"] = winner;
    output["content"][loser == RED ? "0" : "1"] = 0;
    output["content"][winner == RED ? "0" : "1"] = 2;
}

int main() {
    string inputLine;
    getline(cin, inputLine);

    Json::Reader reader;
    Json::Value input, output;
    if (!reader.parse(inputLine, input) || !input.isObject()) return 0;
    const Json::Value &logs = input["log"];
    if (!logs.isArray()) return 0;

    memset(board, 0, sizeof(board));

    if (logs.size() == 0) {
        output["command"] = "request";
        output["display"]["action"] = "WAIT_LAYOUT";
        writeLayoutRequest(output["content"], "0", RED);
        writeLayoutRequest(output["content"], "1", BLUE);
        Json::FastWriter writer;
        cout << writer.write(output);
        return 0;
    }

    int redLayout[6], blueLayout[6];
    bool redValid = logs.size() > 1 && readLayout(logs[1], "0", reader, redLayout);
    bool blueValid = logs.size() > 1 && readLayout(logs[1], "1", reader, blueLayout);
    if (!redValid || !blueValid) {
        if (!redValid && !blueValid) {
            output["command"] = "finish";
            output["display"]["err"] = "INVALIDLAYOUT";
            output["display"]["winner"] = 2;
            output["content"]["0"] = 0;
            output["content"]["1"] = 0;
        } else {
            finishInvalid(output, redValid ? BLUE : RED, "INVALIDLAYOUT");
        }
        Json::FastWriter writer;
        cout << writer.write(output);
        return 0;
    }

    placeLayout(RED, redLayout);
    placeLayout(BLUE, blueLayout);
    int redCode = encodeLayout(redLayout);
    int blueCode = encodeLayout(blueLayout);

    if (logs.size() == 2) {
        output["command"] = "request";
        writeInitialDisplay(output["display"], redLayout, blueLayout);
        writeBoard(output["display"]);
        writeMoveRequest(output["content"], RED, rollDice(), redCode, blueCode,
                         -1, -1, -1, -1);
        Json::FastWriter writer;
        cout << writer.write(output);
        return 0;
    }

    int moveIndex = 0;
    for (int logIndex = 3; logIndex < (int)logs.size(); logIndex += 2, ++moveIndex) {
        int color = moveIndex % 2 == 0 ? RED : BLUE;
        string playerKey = color == RED ? "0" : "1";
        bool latest = logIndex == (int)logs.size() - 1;
        int dice = readDice(logs[logIndex - 1], playerKey);

        Json::Value response;
        bool parsed = dice != 0 && readResponse(logs[logIndex], playerKey, reader, response) &&
                      response["x0"].isInt() && response["y0"].isInt() &&
                      response["x1"].isInt() && response["y1"].isInt();
        if (!parsed) {
            if (latest) {
                string verdict = logs[logIndex][playerKey]["verdict"].asString();
                finishInvalid(output, color,
                              verdict.empty() || verdict == "OK"
                                  ? "INVALID_INPUT"
                                  : "INVALID_INPUT_VERDICT_" + verdict);
                Json::FastWriter writer;
                cout << writer.write(output);
            }
            return 0;
        }

        int x0 = response["x0"].asInt();
        int y0 = response["y0"].asInt();
        int x1 = response["x1"].asInt();
        int y1 = response["y1"].asInt();
        if (!applyMove(color, dice, x0, y0, x1, y1)) {
            if (latest) {
                finishInvalid(output, color, "INVALIDMOVE");
                Json::FastWriter writer;
                cout << writer.write(output);
            }
            return 0;
        }

        if (!latest) continue;

        output["display"]["x0"] = x0;
        output["display"]["y0"] = y0;
        output["display"]["x1"] = x1;
        output["display"]["y1"] = y1;
        output["display"]["dice"] = dice;
        output["display"]["color"] = color;
        output["display"]["turn"] = moveIndex;
        writeBoard(output["display"]);

        if (hasWon(color)) {
            int loser = color == RED ? BLUE : RED;
            output["command"] = "finish";
            output["display"]["winner"] = color;
            output["content"][color == RED ? "0" : "1"] = 2;
            output["content"][loser == RED ? "0" : "1"] = 0;
        } else {
            int nextColor = color == RED ? BLUE : RED;
            output["command"] = "request";
            writeMoveRequest(output["content"], nextColor, rollDice(), redCode, blueCode,
                             x0, y0, x1, y1);
        }

        Json::FastWriter writer;
        cout << writer.write(output);
        return 0;
    }

    return 0;
}