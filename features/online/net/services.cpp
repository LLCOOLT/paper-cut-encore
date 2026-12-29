#include "services.h"

#include <algorithm>
#include <mutex>
#include <thread>

#include "pcc/http.h"

namespace pce {
namespace online {
namespace {

const uint64_t MAX_ANSWER = 512 * 1024;

struct Finished {
    Services::Done done;
    Answer answer;
};

struct Queue {
    std::mutex mutex;
    std::vector<Finished> finished;
};

/** Never deleted: a request may still be on its way when the program ends. */
Queue& GetQueue() {
    static Queue* queue = new Queue;
    return *queue;
}

pcc::http::Options GetOptions(const std::string& relay) {
    pcc::http::Options options;
    options.agent = "paper-cut-encore";
    if (relay.compare(0, 17, "http://127.0.0.1:") == 0) {
        options.localBase = relay;
    }
    return options;
}

void Finish(Services::Done done, Answer answer) {
    Queue& queue = GetQueue();
    std::lock_guard<std::mutex> lock(queue.mutex);
    queue.finished.push_back({std::move(done), std::move(answer)});
}

}  // namespace

std::vector<std::string> Answer::getLines() const {
    std::vector<std::string> lines;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        end = end == std::string::npos ? text.size() : end;
        std::string line = text.substr(at, end - at);
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        lines.push_back(line);
        at = end + 1;
    }
    return lines;
}

void Services::Get(const std::string& relay, const std::string& path, Done done) {
    std::thread([relay, path, done] {
        Answer answer;
        std::vector<uint8_t> body;
        if (pcc::http::Fetch(relay + path, &body, MAX_ANSWER, GetOptions(relay), &answer.error)) {
            answer.status = 200;
            answer.text.assign(body.begin(), body.end());
        }
        Finish(done, answer);
    }).detach();
}

void Services::Post(const std::string& relay, const std::string& path, const std::string& body, Done done) {
    std::thread([relay, path, body, done] {
        Answer answer;
        std::vector<uint8_t> out;
        int status = 0;
        if (pcc::http::Post(relay + path, body, "text/plain", &out, MAX_ANSWER, GetOptions(relay), &status,
                            &answer.error)) {
            answer.status = status;
            answer.text.assign(out.begin(), out.end());
        }
        Finish(done, answer);
    }).detach();
}

void Services::Update() {
    std::vector<Finished> finished;
    {
        Queue& queue = GetQueue();
        std::lock_guard<std::mutex> lock(queue.mutex);
        finished.swap(queue.finished);
    }
    for (Finished& one : finished) {
        one.done(one.answer);
    }
}

std::string GetServiceAddress(const std::string& relay) {
    if (relay.compare(0, 6, "wss://") == 0) {
        return "https://" + relay.substr(6);
    }
    return relay.compare(0, 5, "ws://") == 0 ? "http://" + relay.substr(5) : relay;
}

std::vector<std::string> SplitWords(const std::string& line) {
    std::vector<std::string> words;
    size_t at = 0;
    while ((at = line.find_first_not_of(" \t", at)) != std::string::npos) {
        const size_t end = std::min(line.find_first_of(" \t", at), line.size());
        words.push_back(line.substr(at, end - at));
        at = end;
    }
    return words;
}

}  // namespace online
}  // namespace pce
