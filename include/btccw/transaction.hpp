#ifndef BTCCW_TRANSACTION_HPP
#define BTCCW_TRANSACTION_HPP

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace btccw {

/// Minimal Bitcoin raw-transaction parser / validator.
/// Uses libsecp256k1 to verify that the hex blob contains at least one
/// valid ECDSA signature, confirming it is a signed transaction.
class Transaction {
public:
    /// Parse a hex-encoded raw transaction and validate its structure.
    /// Returns true if the hex is valid and contains plausible signature(s).
    static bool validate(std::string_view raw_hex);

    /// Convert a hex string to raw bytes.
    /// Returns an empty vector on invalid hex.
    static std::vector<uint8_t> hex_to_bytes(std::string_view hex);

    /// Convert raw bytes to a hex string.
    static std::string bytes_to_hex(const uint8_t* data, std::size_t len);

private:
    /// Structurally validate the raw transaction bytes (version, inputs,
    /// outputs, locktime).  Populates `signatures` with extracted DER
    /// signature blobs found in scriptSig / witness fields.
    static bool parse_structure(const std::vector<uint8_t>& raw,
                                std::vector<std::vector<uint8_t>>& signatures,
                                std::vector<std::vector<uint8_t>>& pubkeys);

    /// Verify a single DER-encoded ECDSA signature with secp256k1.
    static bool verify_signature(const std::vector<uint8_t>& sig,
                                 const std::vector<uint8_t>& pubkey);
};

} // namespace btccw

#endif // BTCCW_TRANSACTION_HPP
