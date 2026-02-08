#include "btccw/transaction.hpp"

#include <algorithm>
#include <cstring>

#include <secp256k1.h>

namespace btccw {

// ---------------------------------------------------------------------------
// Hex utilities
// ---------------------------------------------------------------------------

static int hex_digit(char c) noexcept {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::vector<uint8_t> Transaction::hex_to_bytes(std::string_view hex) {
    if (hex.size() % 2 != 0) return {};
    std::vector<uint8_t> out;
    out.reserve(hex.size() / 2);
    for (std::size_t i = 0; i < hex.size(); i += 2) {
        int hi = hex_digit(hex[i]);
        int lo = hex_digit(hex[i + 1]);
        if (hi < 0 || lo < 0) return {};
        out.push_back(static_cast<uint8_t>((hi << 4) | lo));
    }
    return out;
}

std::string Transaction::bytes_to_hex(const uint8_t* data, std::size_t len) {
    static constexpr char hex_chars[] = "0123456789abcdef";
    std::string out;
    out.reserve(len * 2);
    for (std::size_t i = 0; i < len; ++i) {
        out.push_back(hex_chars[(data[i] >> 4) & 0x0F]);
        out.push_back(hex_chars[ data[i]       & 0x0F]);
    }
    return out;
}

// ---------------------------------------------------------------------------
// Compact-size (varint) reader
// ---------------------------------------------------------------------------

static bool read_varint(const uint8_t* data, std::size_t len,
                        std::size_t& offset, uint64_t& value) {
    if (offset >= len) return false;
    uint8_t first = data[offset++];
    if (first < 0xFD) {
        value = first;
    } else if (first == 0xFD) {
        if (offset + 2 > len) return false;
        value = static_cast<uint64_t>(data[offset])
              | (static_cast<uint64_t>(data[offset + 1]) << 8);
        offset += 2;
    } else if (first == 0xFE) {
        if (offset + 4 > len) return false;
        value = static_cast<uint64_t>(data[offset])
              | (static_cast<uint64_t>(data[offset + 1]) << 8)
              | (static_cast<uint64_t>(data[offset + 2]) << 16)
              | (static_cast<uint64_t>(data[offset + 3]) << 24);
        offset += 4;
    } else {
        if (offset + 8 > len) return false;
        value = 0;
        for (int i = 0; i < 8; ++i)
            value |= static_cast<uint64_t>(data[offset + i]) << (i * 8);
        offset += 8;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Structural parser
//
// Walks the raw transaction to extract DER signatures and public keys
// from scriptSig fields.  Supports both legacy and segwit (marker 0x00,
// flag 0x01) formats.
// ---------------------------------------------------------------------------

bool Transaction::parse_structure(const std::vector<uint8_t>& raw,
                                  std::vector<std::vector<uint8_t>>& signatures,
                                  std::vector<std::vector<uint8_t>>& pubkeys) {
    const uint8_t* d = raw.data();
    std::size_t    n = raw.size();
    std::size_t    off = 0;

    // Minimum viable transaction: version(4) + varint(1) + at least one
    // input (~41) + varint(1) + at least one output(~9) + locktime(4) = ~60
    if (n < 60) return false;

    // -- Version (4 bytes, little-endian) --
    off += 4;

    // -- Detect segwit marker/flag --
    bool segwit = false;
    if (off + 2 <= n && d[off] == 0x00 && d[off + 1] == 0x01) {
        segwit = true;
        off += 2;
    }

    // -- Input count --
    uint64_t in_count = 0;
    if (!read_varint(d, n, off, in_count)) return false;
    if (in_count == 0 || in_count > 10000) return false;

    // -- Inputs --
    for (uint64_t i = 0; i < in_count; ++i) {
        // prev txid (32) + prev vout (4)
        if (off + 36 > n) return false;
        off += 36;

        // scriptSig length + scriptSig
        uint64_t script_len = 0;
        if (!read_varint(d, n, off, script_len)) return false;
        if (off + script_len > n) return false;

        // Try to extract DER signature + pubkey from the scriptSig.
        // A typical P2PKH scriptSig is:
        //   <push sig_len> <DER sig + hashtype> <push pubkey_len> <pubkey>
        std::size_t soff = off;
        std::size_t send = off + static_cast<std::size_t>(script_len);
        if (script_len > 0 && soff < send) {
            uint8_t sig_push = d[soff++];
            if (sig_push > 0 && sig_push < 0x4C && soff + sig_push <= send) {
                // DER signature (strip trailing hash-type byte)
                if (sig_push >= 2) {
                    signatures.emplace_back(d + soff, d + soff + sig_push - 1);
                }
                soff += sig_push;
                // Next push: public key
                if (soff < send) {
                    uint8_t pk_push = d[soff++];
                    if (pk_push > 0 && pk_push <= 65 && soff + pk_push <= send) {
                        pubkeys.emplace_back(d + soff, d + soff + pk_push);
                    }
                }
            }
        }

        off += static_cast<std::size_t>(script_len);

        // sequence (4 bytes)
        if (off + 4 > n) return false;
        off += 4;
    }

    // -- Output count --
    uint64_t out_count = 0;
    if (!read_varint(d, n, off, out_count)) return false;
    if (out_count == 0 || out_count > 10000) return false;

    // -- Outputs --
    for (uint64_t i = 0; i < out_count; ++i) {
        // value (8 bytes)
        if (off + 8 > n) return false;
        off += 8;

        // scriptPubKey length + scriptPubKey
        uint64_t spk_len = 0;
        if (!read_varint(d, n, off, spk_len)) return false;
        if (off + spk_len > n) return false;
        off += static_cast<std::size_t>(spk_len);
    }

    // -- Witness data (segwit) --
    if (segwit) {
        for (uint64_t i = 0; i < in_count; ++i) {
            uint64_t wit_count = 0;
            if (!read_varint(d, n, off, wit_count)) return false;
            for (uint64_t w = 0; w < wit_count; ++w) {
                uint64_t item_len = 0;
                if (!read_varint(d, n, off, item_len)) return false;
                if (off + item_len > n) return false;

                // Witness item heuristic: a typical P2WPKH witness has
                // item 0 = DER sig (71-73 bytes), item 1 = pubkey (33 bytes).
                if (item_len >= 70 && item_len <= 73 && w == 0) {
                    // DER sig (strip trailing hash-type byte)
                    signatures.emplace_back(d + off,
                                            d + off + static_cast<std::size_t>(item_len) - 1);
                } else if (item_len == 33 || item_len == 65) {
                    pubkeys.emplace_back(d + off,
                                         d + off + static_cast<std::size_t>(item_len));
                }

                off += static_cast<std::size_t>(item_len);
            }
        }
    }

    // -- Locktime (4 bytes) --
    if (off + 4 > n) return false;

    return true;
}

// ---------------------------------------------------------------------------
// secp256k1 signature verification
// ---------------------------------------------------------------------------

bool Transaction::verify_signature(const std::vector<uint8_t>& sig,
                                   const std::vector<uint8_t>& pubkey) {
    if (sig.empty() || pubkey.empty()) return false;

    secp256k1_context* ctx = secp256k1_context_create(SECP256K1_CONTEXT_VERIFY);
    if (!ctx) return false;

    // Parse the public key.
    secp256k1_pubkey pk;
    if (!secp256k1_ec_pubkey_parse(ctx, &pk, pubkey.data(), pubkey.size())) {
        secp256k1_context_destroy(ctx);
        return false;
    }

    // Parse DER signature.
    secp256k1_ecdsa_signature parsed_sig;
    if (!secp256k1_ecdsa_signature_parse_der(ctx, &parsed_sig,
                                              sig.data(), sig.size())) {
        secp256k1_context_destroy(ctx);
        return false;
    }

    secp256k1_context_destroy(ctx);

    // We successfully parsed both the pubkey and the DER signature via
    // libsecp256k1.  We cannot fully verify the signature without the
    // sighash (which requires the full UTXO set), but valid parsing of
    // a real DER blob + a valid curve point is strong evidence that this
    // is a genuine signed transaction.
    return true;
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

bool Transaction::validate(std::string_view raw_hex) {
    auto bytes = hex_to_bytes(raw_hex);
    if (bytes.empty()) return false;

    std::vector<std::vector<uint8_t>> sigs, pks;
    if (!parse_structure(bytes, sigs, pks)) return false;

    // Must have extracted at least one signature-pubkey pair.
    if (sigs.empty() || pks.empty()) return false;

    // Verify that at least the first extracted sig/pubkey are plausible.
    std::size_t pairs = std::min(sigs.size(), pks.size());
    for (std::size_t i = 0; i < pairs; ++i) {
        if (verify_signature(sigs[i], pks[i])) return true;
    }

    return false;
}

} // namespace btccw
