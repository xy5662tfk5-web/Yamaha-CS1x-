#include "cs1x/cs1x_wave_rom_set.hpp"

#include <exception>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

void printUsage(std::ostream& out) {
    out << "Usage: cs1x_wave_rom_audit [--ic20 PATH] [--ic21 PATH]\n"
           "\n"
           "Load one or both physical CS1x Wave ROM images and print a JSON\n"
           "manifest containing the expected chip identity, file size, CRC32\n"
           "and SHA-256. No ROM images are distributed with this project.\n"
           "\n"
           "The hashes identify bytes only; they do not prove Yamaha origin\n"
           "or establish the physical SWP00 address/chip-select mapping.\n";
}

void writeJsonString(std::ostream& out, const std::string& value) {
    out << '"';
    for (const unsigned char ch : value) {
        switch (ch) {
        case '"': out << "\\\""; break;
        case '\\': out << "\\\\"; break;
        case '\n': out << "\\n"; break;
        case '\r': out << "\\r"; break;
        case '\t': out << "\\t"; break;
        default:
            if (ch < 0x20u) {
                out << "\\u" << std::hex << std::setw(4)
                    << std::setfill('0') << static_cast<unsigned>(ch)
                    << std::dec << std::setfill(' ');
            } else {
                out << static_cast<char>(ch);
            }
        }
    }
    out << '"';
}

void writeChip(std::ostream& out, const cs1x::WaveRomChipAudit& audit,
               bool first) {
    if (!first) out << ",\n";
    const auto& spec = audit.spec;
    out << "    {\n"
        << "      \"reference\": ";
    writeJsonString(out, std::string(spec.boardReferenceDesignator));
    out << ",\n      \"logical_name\": ";
    writeJsonString(out, std::string(spec.logicalName));
    out << ",\n      \"part_marking\": ";
    writeJsonString(out, std::string(spec.partMarking));
    out << ",\n      \"yamaha_part_number\": ";
    writeJsonString(out, std::string(spec.yamahaPartNumber));
    out << ",\n      \"capacity_bits\": " << spec.capacityBits
        << ",\n      \"capacity_bytes\": " << spec.capacityBytes
        << ",\n      \"address_bits_in_8bit_organization\": "
        << static_cast<unsigned>(spec.addressBitsIn8BitOrganization)
        << ",\n      \"data_bits\": "
        << static_cast<unsigned>(spec.dataBits)
        << ",\n      \"loaded\": " << (audit.loaded ? "true" : "false")
        << ",\n      \"actual_bytes\": ";
    if (audit.loaded) out << audit.actualBytes;
    else out << "null";
    out << ",\n      \"crc32\": ";
    if (audit.loaded) {
        std::ostringstream crc;
        crc << std::hex << std::nouppercase << std::setw(8)
            << std::setfill('0') << audit.crc32;
        writeJsonString(out, crc.str());
    } else {
        out << "null";
    }
    out << ",\n      \"sha256\": ";
    if (audit.loaded) writeJsonString(out, audit.sha256);
    else out << "null";
    out << "\n    }";
}

} // namespace

int main(int argc, char** argv) {
    std::string wave1Path;
    std::string wave2Path;

    try {
        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--help" || arg == "-h") {
                printUsage(std::cout);
                return 0;
            }
            if (arg == "--ic20" || arg == "--ic21") {
                if (i + 1 >= argc) {
                    throw std::invalid_argument("missing path after " + arg);
                }
                std::string& target = arg == "--ic20" ? wave1Path : wave2Path;
                if (!target.empty()) {
                    throw std::invalid_argument("option supplied more than once: " + arg);
                }
                target = argv[++i];
                if (target.empty()) {
                    throw std::invalid_argument("empty path for " + arg);
                }
                continue;
            }
            throw std::invalid_argument("unknown argument: " + arg);
        }

        if (wave1Path.empty() && wave2Path.empty()) {
            printUsage(std::cerr);
            throw std::invalid_argument("provide at least one of --ic20 or --ic21");
        }

        cs1x::Cs1xWaveRomSet roms;
        if (!wave1Path.empty()) roms.loadWaveRom1(wave1Path);
        if (!wave2Path.empty()) roms.loadWaveRom2(wave2Path);

        const auto audits = roms.auditAll();
        std::cout << "{\n"
                  << "  \"schema\": \"cs1x-wave-rom-audit-v1\",\n"
                  << "  \"digest_scope\": \"byte_identity_only\",\n"
                  << "  \"dump_authenticity_verified\": false,\n"
                  << "  \"swp00_address_map_verified\": false,\n"
                  << "  \"roms\": [\n";
        writeChip(std::cout, audits[0], true);
        writeChip(std::cout, audits[1], false);
        std::cout << "\n  ]\n}\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "cs1x_wave_rom_audit: " << error.what() << '\n';
        return 2;
    }
}
