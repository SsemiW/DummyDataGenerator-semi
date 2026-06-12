/*
 * SemiOMS 더미 데이터 생성기 - PoC
 * 반도체 시료 생산주문관리 시스템 테스트용 더미 데이터를 생성하여 JSON DB에 추가
 *
 * 출력 파일:
 *   samples.json  - 시료 데이터  (DataPersistence 형식)
 *   orders.json   - 주문 데이터  (ConsoleMVC 형식)
 */

#include <iostream>
#include <fstream>
#include <filesystem>
#include <string>
#include <vector>
#include <random>
#include <cmath>
#include <algorithm>
#include <format>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace fs = std::filesystem;

// =============================================================================
// 데이터 모델
// =============================================================================

struct SampleData {
    int64_t     id;
    std::string name;
    double      avgProductionTime;  // 평균 생산시간 (분)
    double      yield;              // 수율 (%, 0~100)
};

struct OrderData {
    int         id;
    int         sampleId;
    std::string customerName;
    int         quantity;
    std::string status;     // RESERVED / PRODUCING / CONFIRMED / RELEASE / REJECTED
    std::string createdAt;  // YYYY-MM-DD HH:MM:SS
};

// =============================================================================
// JSON 직렬화 (외부 라이브러리 없이 직접 구현)
// =============================================================================

static std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
        case '"':  out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b";  break;
        case '\f': out += "\\f";  break;
        case '\n': out += "\\n";  break;
        case '\r': out += "\\r";  break;
        case '\t': out += "\\t";  break;
        default:
            if (c < 0x20) {
                char buf[8];
                snprintf(buf, sizeof(buf), "\\u%04x", (unsigned)c);
                out += buf;
            } else {
                out += static_cast<char>(c);
            }
        }
    }
    return out;
}

static std::string serializeSample(const SampleData& s) {
    return std::format(
        "    {{\n"
        "        \"id\": {},\n"
        "        \"name\": \"{}\",\n"
        "        \"avgProductionTime\": {:.1f},\n"
        "        \"yield\": {:.1f}\n"
        "    }}",
        s.id,
        jsonEscape(s.name),
        s.avgProductionTime,
        s.yield
    );
}

static std::string serializeOrder(const OrderData& o) {
    return std::format(
        "    {{\n"
        "        \"id\": {},\n"
        "        \"sampleId\": {},\n"
        "        \"customerName\": \"{}\",\n"
        "        \"quantity\": {},\n"
        "        \"status\": \"{}\",\n"
        "        \"createdAt\": \"{}\"\n"
        "    }}",
        o.id, o.sampleId,
        jsonEscape(o.customerName),
        o.quantity,
        o.status,
        o.createdAt
    );
}

// JSON 배열 파일로 저장 (기존 내용 덮어쓰기)
template<typename T, typename SerializeFn>
static bool writeJsonFile(const std::vector<T>& items,
                          const fs::path& path,
                          SerializeFn serialize) {
    try {
        fs::create_directories(path.parent_path());
    } catch (const std::exception& e) {
        std::cerr << "[오류] 디렉터리 생성 실패: " << e.what() << "\n";
        return false;
    }

    std::ofstream file(path, std::ios::out | std::ios::trunc);
    if (!file.is_open()) {
        std::cerr << "[오류] 파일 열기 실패: " << path.string() << "\n";
        return false;
    }

    file << "[\n";
    for (size_t i = 0; i < items.size(); ++i) {
        file << serialize(items[i]);
        if (i + 1 < items.size()) file << ",";
        file << "\n";
    }
    file << "]\n";
    return true;
}

// 기존 JSON 파일에서 최대 ID 값 읽기 (신규 레코드 시작 ID 산출용)
static int64_t readMaxId(const fs::path& path) {
    if (!fs::exists(path)) return 0;

    std::ifstream file(path);
    std::string content((std::istreambuf_iterator<char>(file)),
                         std::istreambuf_iterator<char>());

    int64_t maxId = 0;
    size_t  pos   = 0;
    while ((pos = content.find("\"id\":", pos)) != std::string::npos) {
        pos += 5;
        while (pos < content.size() && std::isspace(static_cast<unsigned char>(content[pos])))
            ++pos;
        int64_t id = 0;
        bool    hasDigit = false;
        while (pos < content.size() && std::isdigit(static_cast<unsigned char>(content[pos]))) {
            id = id * 10 + (content[pos++] - '0');
            hasDigit = true;
        }
        if (hasDigit) maxId = std::max(maxId, id);
    }
    return maxId;
}

// =============================================================================
// 더미 데이터 생성기
// =============================================================================

class DummyDataGenerator {
public:
    explicit DummyDataGenerator(unsigned seed = std::random_device{}())
        : rng_(seed) {}

    // ── 시료(Sample) 생성 ─────────────────────────────────────────────────────
    std::vector<SampleData> generateSamples(int count, int64_t startId = 1) {
        // 제품 계열 + 사양 조합 카탈로그
        struct TypeSpec { const char* type; const char* spec; };
        static constexpr TypeSpec CATALOG[] = {
            // DRAM 계열
            { "DDR5",     "8Gb"  }, { "DDR5",     "16Gb" }, { "DDR5",    "32Gb"  },
            { "LPDDR5",   "8Gb"  }, { "LPDDR5X",  "16Gb" },
            { "HBM3",     "24Gb" }, { "HBM3E",    "36Gb" },
            // NAND 계열
            { "V-NAND",   "256Gb"}, { "V-NAND",   "512Gb"}, { "QLC-NAND","1Tb"  },
            { "UFS",      "256Gb"}, { "UFS",      "512Gb"},
            // CIS 계열
            { "CIS",      "50MP" }, { "CIS",      "108MP"}, { "ISOCELL", "200MP" },
            // 전력반도체 계열
            { "IGBT",     "650V" }, { "SiC-FET",  "1200V"}, { "PMIC",    "5A"   },
        };
        static constexpr int CAT_CNT = static_cast<int>(std::size(CATALOG));

        std::vector<SampleData> result;
        result.reserve(count);

        for (int i = 0; i < count; ++i) {
            SampleData s;
            s.id = startId + i;

            int catIdx = i % CAT_CNT;

            s.name = std::string(CATALOG[catIdx].type)
                   + "-" + CATALOG[catIdx].spec;

            // CAT_CNT 초과 시 중복 방지용 번호 접미사
            int cycle = i / CAT_CNT;
            if (cycle > 0)
                s.name += "-" + std::to_string(cycle + 1);

            // 평균 생산시간: 5.0 ~ 120.0 분
            s.avgProductionTime = round1(uniformReal(5.0, 120.0));
            // 수율: 50.0 ~ 99.9 %
            s.yield = round1(uniformReal(50.0, 99.9));

            result.push_back(s);
        }
        return result;
    }

    // ── 주문(Order) 생성 ──────────────────────────────────────────────────────
    std::vector<OrderData> generateOrders(int count,
                                          const std::vector<SampleData>& samples,
                                          int startId = 1) {
        static constexpr const char* CUSTOMERS[] = {
            "삼성전자", "SK하이닉스", "마이크론코리아", "인텔코리아",
            "LG이노텍", "DB하이텍", "네패스아크", "한미반도체",
            "이오테크닉스", "원익IPS", "피에스케이홀딩스", "솔브레인"
        };
        // 상태 분포 (RESERVED 30 / PRODUCING 20 / CONFIRMED 25 / RELEASE 20 / REJECTED 5)
        static constexpr const char* STATUSES[] =
            { "RESERVED","PRODUCING","CONFIRMED","RELEASE","REJECTED" };
        static constexpr int WEIGHTS[] = { 30, 20, 25, 20, 5 };

        std::vector<OrderData> result;
        result.reserve(count);

        for (int i = 0; i < count; ++i) {
            OrderData o;
            o.id = startId + i;

            // 시료 ID: 생성된 시료 중 임의 선택
            if (!samples.empty()) {
                int idx = uniformInt(0, static_cast<int>(samples.size()) - 1);
                o.sampleId = static_cast<int>(samples[idx].id);
            } else {
                o.sampleId = uniformInt(1, 10);
            }

            o.customerName = CUSTOMERS[uniformInt(0, static_cast<int>(std::size(CUSTOMERS)) - 1)];
            o.quantity      = uniformInt(10, 500);
            o.status        = weightedPick(STATUSES, WEIGHTS, static_cast<int>(std::size(STATUSES)));
            o.createdAt     = makeTimestamp(i, count);

            result.push_back(o);
        }
        return result;
    }

private:
    std::mt19937 rng_;

    double uniformReal(double lo, double hi) {
        return std::uniform_real_distribution<double>(lo, hi)(rng_);
    }
    int uniformInt(int lo, int hi) {
        return std::uniform_int_distribution<int>(lo, hi)(rng_);
    }
    static double round1(double v) { return std::round(v * 10.0) / 10.0; }

    // 가중치 기반 랜덤 선택
    const char* weightedPick(const char* const* arr, const int* weights, int n) {
        int total = 0;
        for (int i = 0; i < n; ++i) total += weights[i];
        int r = uniformInt(0, total - 1), cum = 0;
        for (int i = 0; i < n; ++i) {
            cum += weights[i];
            if (r < cum) return arr[i];
        }
        return arr[0];
    }

    // 타임스탬프: 2026-06-01 ~ 2026-06-30 균등 분포
    std::string makeTimestamp(int idx, int total) {
        int slots = std::max(total, 1);
        long long totalMins = static_cast<long long>(idx) * 29LL * 24 * 60 / slots;
        int day    = 1 + static_cast<int>(totalMins / (24 * 60));
        int hour   = 8 + static_cast<int>((totalMins / 60) % 10);
        int minute = static_cast<int>(totalMins % 60);
        return std::format("2026-06-{:02d} {:02d}:{:02d}:00",
                           std::min(day, 30), hour, minute);
    }
};

// =============================================================================
// 콘솔 UI 헬퍼
// =============================================================================

static void printLine() {
    std::cout << "──────────────────────────────────────────────\n";
}

static int promptInt(const char* msg, int def) {
    std::cout << msg << " [기본: " << def << "]: ";
    std::string line;
    std::getline(std::cin, line);
    if (line.empty()) return def;
    try { return std::stoi(line); } catch (...) { return def; }
}

static std::string promptStr(const char* msg, const std::string& def) {
    std::cout << msg << "\n  [기본: " << def << "]: ";
    std::string line;
    std::getline(std::cin, line);
    return line.empty() ? def : line;
}

// =============================================================================
// Main
// =============================================================================

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    std::cout << "\n";
    std::cout << "╔════════════════════════════════════════════╗\n";
    std::cout << "║       반도체 시료 생산주문관리 시스템      ║\n";
    std::cout << "║             더미 데이터 생성기             ║\n";
    std::cout << "╚════════════════════════════════════════════╝\n";

    fs::path outputDir = fs::current_path() / "output";
    DummyDataGenerator gen;

    while (true) {
        std::cout << "\n";
        printLine();
        std::cout << "출력 경로: " << outputDir.string() << "\n";
        printLine();
        std::cout << "  1. 시료(Sample) 더미 데이터 생성\n";
        std::cout << "  2. 주문(Order)  더미 데이터 생성\n";
        std::cout << "  3. 전체 더미 데이터 일괄 생성\n";
        std::cout << "  4. 출력 경로 변경\n";
        std::cout << "  0. 종료\n";
        printLine();
        std::cout << "선택> ";

        std::string choiceStr;
        std::getline(std::cin, choiceStr);
        int choice = -1;
        try { choice = std::stoi(choiceStr); } catch (...) {}

        if (choice == 0) {
            std::cout << "\n프로그램을 종료합니다.\n";
            break;
        }

        if (choice == 4) {
            outputDir = fs::path(promptStr("새 출력 경로 입력", outputDir.string()));
            std::cout << "출력 경로 변경됨: " << outputDir.string() << "\n";
            continue;
        }

        if (choice == 1 || choice == 3) {
            int      count   = promptInt("생성할 시료 수", 10);
            fs::path out     = outputDir / "samples.json";
            int64_t  startId = readMaxId(out) + 1;

            auto samples = gen.generateSamples(count, startId);
            if (writeJsonFile(samples, out, serializeSample)) {
                std::cout << "\n[완료] 시료 " << count << "개 생성\n";
                std::cout << "  ID 범위: " << startId << " ~ " << (startId + count - 1) << "\n";
                std::cout << "  출력 파일: " << out.string() << "\n";
                std::cout << "\n[미리보기]\n" << serializeSample(samples[0]) << "\n";
            }
            if (choice == 1) continue;

            int      orderCount = promptInt("생성할 주문 수", 30);
            fs::path oOut       = outputDir / "orders.json";
            int      oStartId   = static_cast<int>(readMaxId(oOut)) + 1;

            auto orders = gen.generateOrders(orderCount, samples, oStartId);
            if (writeJsonFile(orders, oOut, serializeOrder)) {
                std::cout << "\n[완료] 주문 " << orderCount << "개 생성\n";
                std::cout << "  ID 범위: " << oStartId << " ~ " << (oStartId + orderCount - 1) << "\n";
                std::cout << "  출력 파일: " << oOut.string() << "\n";
                std::cout << "\n[미리보기]\n" << serializeOrder(orders[0]) << "\n";
            }

            printLine();
            std::cout << "[요약] 전체 생성 완료\n";
            std::cout << "  시료: " << count      << "개\n";
            std::cout << "  주문: " << orderCount << "개\n";
            std::cout << "  출력: " << outputDir.string() << "\\\n";
            printLine();
            continue;
        }

        if (choice == 2) {
            int      count      = promptInt("생성할 주문 수", 20);
            int      sampleSize = promptInt("참조 시료 수 (sampleId 범위)", 10);
            fs::path out        = outputDir / "orders.json";
            int      startId    = static_cast<int>(readMaxId(out)) + 1;

            auto refSamples = gen.generateSamples(sampleSize, 1);
            auto orders     = gen.generateOrders(count, refSamples, startId);
            if (writeJsonFile(orders, out, serializeOrder)) {
                std::cout << "\n[완료] 주문 " << count << "개 생성\n";
                std::cout << "  ID 범위: " << startId << " ~ " << (startId + count - 1) << "\n";
                std::cout << "  출력 파일: " << out.string() << "\n";
                std::cout << "\n[미리보기]\n" << serializeOrder(orders[0]) << "\n";
            }
            continue;
        }

        std::cout << "잘못된 입력입니다. 다시 선택하세요.\n";
    }

    return 0;
}
