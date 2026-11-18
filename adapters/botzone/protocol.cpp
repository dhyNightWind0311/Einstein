#include "protocol.h"
#include "einstein/rules.h"

#include <json/json.h>
#include <iostream>
#include <sstream>
#include <string>

namespace einstein::botzone {

int handleRequest(std::istream& input, std::ostream& output, std::ostream& errors) {
    std::string line;
    if (!std::getline(input, line)) {
        errors << "Expected one JSON request\n";
        return 1;
    }

    Json::Value request;
    Json::CharReaderBuilder reader;
    reader["failIfExtra"] = true;
    std::istringstream message(line);
    std::string reason;
    if (!Json::parseFromStream(reader, message, &request, &reason) || !request.isObject()) {
        errors << "Invalid JSON request\n";
        return 1;
    }
    if (request["phase"] != "layout") {
        errors << "Only the layout phase is implemented\n";
        return 1;
    }
    Json::Value response;
    for (int number : orderedLayout) {
        response["layout"].append(number);
    }
    Json::StreamWriterBuilder writer;
    writer["indentation"] = "";
    output << Json::writeString(writer, response) << '\n';
    return output ? 0 : 1;
}

}  // namespace einstein::botzone
