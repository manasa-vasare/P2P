// ============================================================================
// test_fountain.cpp - Verification for Rateless Fountain / LT Peeling Decoder
// ============================================================================
#include "engine/coding/fountain_code.hpp"
#include <iostream>
#include <vector>
#include <string>
#include <cassert>
#include <iomanip>

int main() {
    std::cout << "=================================================================\n";
    std::cout << "  TESTING MODERN RATELESS FOUNTAIN (LUBY TRANSFORM) CODEC        \n";
    std::cout << "=================================================================\n";

    // 1. Prepare sample data
    std::string sample = "Distributed Operating Systems & Resilient Pure P2P Engine.\n"
                         "Belief-Propagation Peeling Decoder with Dual-Stage GF(2) Inactivation.\n";
    while (sample.size() < 128 * 1024) {
        sample += "Rateless Fountain Code chunk stream payload verification block.\n";
    }

    std::vector<uint8_t> original_bytes(sample.begin(), sample.end());
    std::cout << "[1] Original File Size: " << original_bytes.size() << " bytes\n";

    // 2. Initialize Codec with 16 KB symbol size
    FountainCodec codec(16 * 1024);
    uint64_t orig_size = 0;
    auto source_symbols = codec.split_into_symbols(original_bytes, orig_size);
    size_t K = source_symbols.size();
    std::cout << "[2] Sliced into K = " << K << " Source Symbols (16 KB each)\n";

    // 3. Rateless Fountain Encoder: generate 1.5 * K droplets (50% overhead available)
    size_t N = K + (K / 2) + 2;
    std::cout << "[3] Generating N = " << N << " Encoded Droplets via Soliton Sampling...\n";
    auto droplets = codec.encode(source_symbols, N);
    std::cout << "    Successfully generated " << droplets.size() << " fountain droplets.\n";

    // 4. Simulate severe network loss: drop packets (simulating 2 dead peers / lossy network)
    std::vector<Droplet> received;
    for (size_t i = 0; i < droplets.size(); ++i) {
        // Simulating packet loss on network: droplets 1 and 3 dropped
        if (i != 1 && i != 3) {
            received.push_back(droplets[i]);
        }
    }
    std::cout << "[4] Simulated Lossy P2P Network: Received " << received.size()
              << " droplets out of " << droplets.size() << " (dropped packets #1 & #3)\n";

    // 5. Decode using Belief-Propagation Peeling Decoder
    std::vector<std::vector<uint8_t>> decoded_symbols;
    std::vector<std::string> peel_log;
    bool success = codec.decode(received, K, decoded_symbols, peel_log);

    std::cout << "[5] Peeling Decoder Execution:\n";
    for (const auto& log : peel_log) {
        std::cout << "    " << log << "\n";
    }

    if (!success) {
        std::cerr << "[FAIL] Peeling decoder could not resolve full rank!\n";
        return 1;
    }

    // 6. Reassemble and verify bit-perfection
    auto restored = codec.reassemble(decoded_symbols, orig_size);
    std::cout << "[6] Reassembled file size: " << restored.size() << " bytes\n";

    if (restored == original_bytes) {
        std::cout << "\n=================================================================\n";
        std::cout << "  TEST PASSED: 100% BIT-PERFECT RECONSTRUCTION ACHIEVED!         \n";
        std::cout << "  Modern Fountain Codec solved all packets via Peeling Decoder!  \n";
        std::cout << "=================================================================\n";
        return 0;
    } else {
        std::cerr << "[FAIL] Restored data mismatch!\n";
        return 1;
    }
}
