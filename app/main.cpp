#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <string>
#include <utility>

#include <httplib.h>
#include <nlohmann/json.hpp>

#include "itmo_search/document.hpp"
#include "itmo_search/index.hpp"
#include "itmo_search/search_result.hpp"

namespace {

constexpr const char* kDefaultHost = "0.0.0.0";
constexpr int         kDefaultPort = 8080;

using json = nlohmann::json;

itmo_search::Document parseDocument(const json& j) {
    itmo_search::Document doc;
    doc.id          = j.value("id", std::string{});
    doc.title       = j.value("title", std::string{});
    doc.description = j.value("description", std::string{});
    doc.category    = j.value("category", std::string{});
    doc.price       = j.value("price", 0.0);
    doc.created_at  = j.value("created_at", std::int64_t{0});
    return doc;
}

void writeJson(httplib::Response& res, int status, const json& body) {
    res.status = status;
    res.set_content(body.dump(), "application/json");
}

}  // namespace

int main(int /*argc*/, char** /*argv*/) {
    itmo_search::Index index;
    httplib::Server    server;

    // POST /v1/ads
    server.Post("/v1/ads", [&](const httplib::Request& req, httplib::Response& res) {
        try {
            const auto j = json::parse(req.body);
            auto doc = parseDocument(j);
            if (doc.id.empty()) {
                writeJson(res, 400, {{"error", "id is required"}});
                return;
            }
            index.add(std::move(doc));
            writeJson(res, 201, {{"ok", true}});
        } catch (const std::exception& e) {
            writeJson(res, 400, {{"error", "bad json"}, {"detail", e.what()}});
        }
    });

    // DELETE /v1/ads/{id}
    server.Delete(R"(/v1/ads/([^/]+))", [&](const httplib::Request& req, httplib::Response& res) {
        const std::string id = req.matches[1].str();
        index.remove(id);
        res.status = 204;
    });

    // GET /v1/search
    server.Get("/v1/search", [&](const httplib::Request& req, httplib::Response& res) {
        const std::string q        = req.get_param_value("q");
        const std::string category = req.get_param_value("category");
        std::size_t page      = 0;
        std::size_t page_size = 10;
        try {
            if (req.has_param("page")) {
                page = static_cast<std::size_t>(std::stoul(req.get_param_value("page")));
            }
            if (req.has_param("page_size")) {
                page_size = static_cast<std::size_t>(std::stoul(req.get_param_value("page_size")));
            }
        } catch (const std::exception&) {
            writeJson(res, 400, {{"error", "page/page_size must be integers"}});
            return;
        }

        const auto results = index.search(q, category, page, page_size);
        json body = json::array();
        for (const auto& r : results) {
            body.push_back({{"doc_id", r.doc_id}, {"score", r.score}});
        }
        writeJson(res, 200, body);
    });

    std::cout << "search_service listening on " << kDefaultHost << ":" << kDefaultPort << "\n";
    if (!server.listen(kDefaultHost, kDefaultPort)) {
        std::cerr << "failed to bind " << kDefaultHost << ":" << kDefaultPort << "\n";
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
