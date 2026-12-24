#include "core/RoutingResultManifest.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>

#include "constants/Constants.h"
#include "core/RoutingJob.h"
#include "datastructures/JavaFormat.h"
#include "settings/Json.h"
#include "settings/SettingsFieldTable.h"

namespace freerouting::core {

namespace {

using settings::Json;

/** GsonProvider.TwoDecimalFloatAdapter: "%.2f"; null (left out by Gson) when absent or not finite. */
void put_float(Json& p_object, const char* p_key, const std::optional<float>& p_value)
{
    if (p_value && std::isfinite(*p_value))
    {
        p_object[p_key] = Json::number(datastructures::java_format_fixed(*p_value, 2));
    }
}

void put_int(Json& p_object, const char* p_key, const std::optional<int>& p_value)
{
    if (p_value)
    {
        p_object[p_key] = Json::number(std::to_string(*p_value));
    }
}

void put_string(Json& p_object, const char* p_key, const std::optional<std::string>& p_value)
{
    if (p_value)
    {
        p_object[p_key] = Json(*p_value);
    }
}

Json snapshot_json(const ManifestPhaseSnapshot& p_snapshot)
{
    Json json = Json::object();
    if (p_snapshot.board_statistics)
    {
        json["board_statistics"] = p_snapshot.board_statistics->to_json();
    }
    put_float(json, "score", p_snapshot.score);
    put_float(json, "router_score", p_snapshot.router_score);
    put_float(json, "optimizer_score", p_snapshot.optimizer_score);
    put_string(json, "score_source", p_snapshot.score_source);
    put_float(json, "current_router_score", p_snapshot.current_router_score);
    put_float(json, "current_optimizer_score", p_snapshot.current_optimizer_score);
    put_string(json, "current_score_source", p_snapshot.current_score_source);
    return json;
}

Json detail_json(const ManifestPhaseDetail& p_detail)
{
    Json json = Json::object();
    if (p_detail.before)
    {
        json["before"] = snapshot_json(*p_detail.before);
    }
    if (p_detail.after)
    {
        json["after"] = snapshot_json(*p_detail.after);
    }
    put_float(json, "duration_seconds", p_detail.duration_seconds);
    put_float(json, "cpu_seconds", p_detail.cpu_seconds);
    put_int(json, "passes_completed", p_detail.passes_completed);
    put_float(json, "total_allocated_gb", p_detail.total_allocated_gb);
    put_float(json, "peak_heap_mb", p_detail.peak_heap_mb);
    return json;
}

Json resource_usage_json(const RouterJobResourceUsage& p_usage)
{
    Json json = Json::object();
    put_float(json, "cpu_time", p_usage.cpu_time_used);
    put_float(json, "max_memory", p_usage.max_memory_used);
    put_float(json, "peak_memory", p_usage.peak_memory_used);
    put_float(json, "io_read", p_usage.io_read);
    put_float(json, "io_written", p_usage.io_write);
    return json;
}

bool is_blank(const std::string& p_text)
{
    return p_text.find_first_not_of(" \t\n\r\f\v") == std::string::npos;
}

std::string trim(const std::string& p_text)
{
    const auto first = p_text.find_first_not_of(" \t\n\r\f\v");
    if (first == std::string::npos)
    {
        return {};
    }
    const auto last = p_text.find_last_not_of(" \t\n\r\f\v");
    return p_text.substr(first, last - first + 1);
}

// ---- SHA-256 (FIPS 180-4), for Java MessageDigest.getInstance("SHA-256") ----

constexpr std::array<std::uint32_t, 64> SHA256_K = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

std::uint32_t rotr(std::uint32_t p_value, int p_bits)
{
    return (p_value >> p_bits) | (p_value << (32 - p_bits));
}

std::string sha256_hex_of(const std::string& p_data)
{
    std::array<std::uint32_t, 8> h = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                      0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::string message = p_data;
    const std::uint64_t bit_length = static_cast<std::uint64_t>(p_data.size()) * 8;
    message.push_back(static_cast<char>(0x80));
    while (message.size() % 64 != 56)
    {
        message.push_back('\0');
    }
    for (int i = 7; i >= 0; --i)
    {
        message.push_back(static_cast<char>((bit_length >> (i * 8)) & 0xff));
    }
    std::array<std::uint32_t, 64> w{};
    for (std::size_t chunk = 0; chunk < message.size(); chunk += 64)
    {
        for (int i = 0; i < 16; ++i)
        {
            const auto byte = [&](int k) { return static_cast<std::uint32_t>(static_cast<unsigned char>(message[chunk + i * 4 + k])); };
            w[i] = (byte(0) << 24) | (byte(1) << 16) | (byte(2) << 8) | byte(3);
        }
        for (int i = 16; i < 64; ++i)
        {
            const std::uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const std::uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i)
        {
            const std::uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            const std::uint32_t ch = (e & f) ^ (~e & g);
            const std::uint32_t temp1 = hh + s1 + ch + SHA256_K[i] + w[i];
            const std::uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const std::uint32_t temp2 = s0 + maj;
            hh = g;
            g = f;
            f = e;
            e = d + temp1;
            d = c;
            c = b;
            b = a;
            a = temp1 + temp2;
        }
        h[0] += a;
        h[1] += b;
        h[2] += c;
        h[3] += d;
        h[4] += e;
        h[5] += f;
        h[6] += g;
        h[7] += hh;
    }
    static constexpr char HEX[] = "0123456789abcdef";
    std::string result;
    for (std::uint32_t word : h)
    {
        for (int i = 28; i >= 0; i -= 4)
        {
            result.push_back(HEX[(word >> i) & 0xf]);
        }
    }
    return result;
}

} // namespace

ManifestPhaseSnapshot ManifestPhaseSnapshot::from_board_statistics(const scoring::BoardStatistics* p_statistics,
                                                                   const settings::RouterSettings* p_settings,
                                                                   std::optional<std::string> p_score_source)
{
    ManifestPhaseSnapshot snapshot;
    if (p_statistics != nullptr)
    {
        snapshot.board_statistics = *p_statistics;
    }
    snapshot.score_source = std::move(p_score_source);
    if (p_statistics != nullptr && p_settings != nullptr)
    {
        snapshot.router_score = snapshot.board_statistics->get_router_score(*p_settings);
        snapshot.optimizer_score = snapshot.board_statistics->get_optimizer_score(*p_settings);
    }
    return snapshot;
}

ManifestPhaseMetrics& result_phase_metrics(RoutingJob& p_job)
{
    if (p_job.result_phase_metrics == nullptr)
    {
        p_job.result_phase_metrics = std::make_shared<ManifestPhaseMetrics>();
    }
    return *p_job.result_phase_metrics;
}

RoutingResultManifest RoutingResultManifest::from_job(const RoutingJob& p_job, const std::string& p_input_file_path,
                                                      bool p_output_written, int p_exit_code,
                                                      std::optional<int> p_cpu_score)
{
    RoutingResultManifest manifest;
    manifest.generated_at = instant_to_string(std::chrono::system_clock::now());
    manifest.app_version = std::string(constants::FREEROUTING_VERSION);
    manifest.git_sha = resolve_git_sha();
    manifest.fixture = FixtureInfo{};
    if (!p_input_file_path.empty())
    {
        manifest.fixture->filename = std::filesystem::path(p_input_file_path).filename().string();
        manifest.fixture->sha256 = sha256_hex(p_input_file_path);
    }
    manifest.settings_snapshot = p_job.router_settings;
    if (p_job.result_phase_metrics != nullptr)
    {
        manifest.phases = *p_job.result_phase_metrics;
    }
    manifest.final_state = to_string(p_job.get_state());
    manifest.exit_code = p_exit_code;
    manifest.output_written = p_output_written;
    manifest.resource_usage = p_job.get_resource_usage();
    manifest.cpu_score = p_cpu_score;

    if (p_job.board != nullptr)
    {
        manifest.board_statistics = scoring::BoardStatistics(p_job.board.get());
        manifest.bounds = manifest.board_statistics->bounds();
        // Java: job.routerSettings != null && job.routerSettings.scoring != null (always set in C++).
        manifest.normalized_score = manifest.board_statistics->get_router_score(p_job.router_settings);
        if (manifest.phases.optimizer.before || manifest.phases.optimizer.after)
        {
            manifest.optimizer_score = manifest.board_statistics->get_optimizer_score(p_job.router_settings);
        }
    }

    if (p_job.get_current_pass() > 0 && !manifest.phases.autorouter.passes_completed)
    {
        manifest.phases.autorouter.passes_completed = p_job.get_current_pass();
    }

    if (!manifest.phases.autorouter.duration_seconds && p_job.started_at && p_job.finished_at)
    {
        const auto millis =
            std::chrono::duration_cast<std::chrono::milliseconds>(*p_job.finished_at - *p_job.started_at).count();
        manifest.phases.autorouter.duration_seconds = static_cast<float>(static_cast<double>(millis) / 1000.0);
    }
    return manifest;
}

std::string RoutingResultManifest::to_json() const
{
    Json json = Json::object();
    json["schema_version"] = Json::number(std::to_string(schema_version));
    put_string(json, "generated_at", generated_at);
    put_string(json, "app_version", app_version);
    put_string(json, "git_sha", git_sha);
    if (fixture)
    {
        Json fixture_json = Json::object();
        put_string(fixture_json, "filename", fixture->filename);
        put_string(fixture_json, "sha256", fixture->sha256);
        json["fixture"] = std::move(fixture_json);
    }
    if (settings_snapshot)
    {
        json["settings_snapshot"] = settings::settings_to_json(*settings_snapshot);
    }
    Json phases_json = Json::object();
    phases_json["fanout"] = detail_json(phases.fanout);
    phases_json["autorouter"] = detail_json(phases.autorouter);
    phases_json["optimizer"] = detail_json(phases.optimizer);
    json["phases"] = std::move(phases_json);
    if (board_statistics)
    {
        json["board_statistics"] = board_statistics->to_json();
    }
    if (bounds)
    {
        json["bounds"] = scoring::BoardStatistics::bounds_json(*bounds);
    }
    put_float(json, "normalized_score", normalized_score);
    put_float(json, "optimizer_score", optimizer_score);
    if (resource_usage)
    {
        json["resource_usage"] = resource_usage_json(*resource_usage);
    }
    put_string(json, "final_state", final_state);
    json["exit_code"] = Json::number(std::to_string(exit_code));
    json["output_written"] = Json(output_written);
    put_int(json, "cpu_score", cpu_score);
    return json.dump();
}

void RoutingResultManifest::write(const std::string& p_target_path, const RoutingResultManifest& p_manifest)
{
    const std::filesystem::path target(p_target_path);
    if (target.has_parent_path())
    {
        std::filesystem::create_directories(target.parent_path());
    }
    const std::string json = p_manifest.to_json();
    std::ofstream out(target, std::ios::binary | std::ios::trunc);
    if (!out)
    {
        throw std::runtime_error(p_target_path);
    }
    out << json;
    if (!out)
    {
        throw std::runtime_error(p_target_path);
    }
}

std::string RoutingResultManifest::resolve_git_sha()
{
    const char* env = std::getenv("FREEROUTING_GIT_SHA");
    if (env != nullptr && !is_blank(env))
    {
        return trim(env);
    }
    return "unknown";
}

std::string RoutingResultManifest::instant_to_string(std::chrono::system_clock::time_point p_time)
{
    const auto since_epoch = p_time.time_since_epoch();
    auto seconds = std::chrono::floor<std::chrono::seconds>(since_epoch);
    const auto nanos = std::chrono::duration_cast<std::chrono::nanoseconds>(since_epoch - seconds).count();
    const std::time_t time = static_cast<std::time_t>(seconds.count());
    std::tm utc{};
    gmtime_r(&time, &utc);
    char buffer[64];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%S", &utc);
    std::string result(buffer);
    // Java DateTimeFormatter.ISO_INSTANT: the fraction in groups of three digits, left out when zero.
    if (nanos != 0)
    {
        char fraction[16];
        if (nanos % 1'000'000 == 0)
        {
            std::snprintf(fraction, sizeof(fraction), ".%03lld", static_cast<long long>(nanos / 1'000'000));
        }
        else if (nanos % 1'000 == 0)
        {
            std::snprintf(fraction, sizeof(fraction), ".%06lld", static_cast<long long>(nanos / 1'000));
        }
        else
        {
            std::snprintf(fraction, sizeof(fraction), ".%09lld", static_cast<long long>(nanos));
        }
        result += fraction;
    }
    return result + "Z";
}

std::optional<std::string> RoutingResultManifest::sha256_hex(const std::string& p_path)
{
    std::ifstream in(p_path, std::ios::binary);
    if (!in)
    {
        return std::nullopt;
    }
    std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (in.bad())
    {
        return std::nullopt;
    }
    return sha256_hex_of(data);
}

} // namespace freerouting::core
