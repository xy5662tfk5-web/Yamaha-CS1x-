use h8_asm::{analysis, isa, Mode, Target};
use h8_asm::isa::insn::{Ea, Insn, Operand};
use sha1::{Digest, Sha1};
use std::collections::{BTreeSet, HashSet, VecDeque};
use std::env;
use std::fs;
use std::io::{self, Write};
use std::path::PathBuf;

const MU50_ROM_BYTES: usize = 512 * 1024;
const MU50_ROM_CRC32: u32 = 0x9025_20A4;
const MU50_ROM_SHA1: &str = "9ca892920598f9fdf08544dac4c0e54e7d46ee3c";
const CS1X_IC15_ROM_BYTES: usize = 1024 * 1024;
const H8_ADDRESS_SPACE_BYTES: usize = 0x0100_0000;
const TARGET: Target = Target::H8_300H;
const MODE: Mode = Mode::Advanced;

#[derive(Debug)]
struct Options {
    firmware: PathBuf,
    entry: Option<u32>,
    range: Option<(usize, usize)>,
    output: Option<PathBuf>,
    generic_h8_300h: bool,
    expected_size: Option<usize>,
    word_swap: bool,
    cs1x_init_report: bool,
    h8_mode: Option<u8>,
}

fn crc32(bytes: &[u8]) -> u32 {
    let mut crc = 0xffff_ffffu32;
    for &byte in bytes {
        crc ^= u32::from(byte);
        for _ in 0..8 {
            let mask = 0u32.wrapping_sub(crc & 1);
            crc = (crc >> 1) ^ (0xedb8_8320 & mask);
        }
    }
    !crc
}

fn sha1_hex(bytes: &[u8]) -> String {
    let digest = Sha1::digest(bytes);
    digest.iter().map(|b| format!("{b:02x}")).collect()
}

fn validate_mu50_v105_rom(raw: &[u8]) -> Result<(), String> {
    if raw.len() != MU50_ROM_BYTES {
        return Err(format!(
            "expected a 512-KiB MU50 v1.05 program ROM, got {} bytes",
            raw.len()
        ));
    }
    let actual_crc = crc32(raw);
    if actual_crc != MU50_ROM_CRC32 {
        return Err(format!(
            "MU50 firmware CRC32 mismatch: expected {MU50_ROM_CRC32:08X}, got {actual_crc:08X}"
        ));
    }
    let actual_sha1 = sha1_hex(raw);
    if actual_sha1 != MU50_ROM_SHA1 {
        return Err(format!(
            "MU50 firmware SHA-1 mismatch: expected {MU50_ROM_SHA1}, got {actual_sha1}"
        ));
    }
    Ok(())
}

fn validate_generic_h8_300h_rom(raw: &[u8], expected_size: usize) -> Result<(), String> {
    if raw.len() != expected_size {
        return Err(format!(
            "expected a {}-byte generic H8/300H ROM image, got {} bytes",
            expected_size,
            raw.len()
        ));
    }
    if raw.len() < 4 {
        return Err("firmware is too short to contain a reset vector".to_string());
    }
    if raw.len() % 2 != 0 {
        return Err("generic H8/300H firmware length must be even".to_string());
    }
    if raw.len() > H8_ADDRESS_SPACE_BYTES {
        return Err(format!(
            "firmware size exceeds the 24-bit H8 address space ({} bytes)",
            H8_ADDRESS_SPACE_BYTES
        ));
    }
    Ok(())
}

fn swap_16bit_words(raw: &[u8]) -> Result<Vec<u8>, String> {
    if raw.len() % 2 != 0 {
        return Err("firmware length must be even for the H8 word swap".to_string());
    }
    let mut decoded = raw.to_vec();
    for pair in decoded.chunks_exact_mut(2) {
        pair.swap(0, 1);
    }
    Ok(decoded)
}

fn reset_vector(image: &[u8]) -> Result<u32, String> {
    let bytes: [u8; 4] = image
        .get(0..4)
        .ok_or_else(|| "firmware is too short to contain the reset vector".to_string())?
        .try_into()
        .map_err(|_| "invalid reset vector".to_string())?;
    let raw = u32::from_be_bytes(bytes);
    Ok(raw & 0x00ff_ffff)
}

fn parse_number(value: &str) -> Result<usize, String> {
    let trimmed = value.trim();
    if let Some(hex) = trimmed.strip_prefix("0x").or_else(|| trimmed.strip_prefix("0X")) {
        usize::from_str_radix(hex, 16)
            .map_err(|e| format!("invalid hexadecimal number '{value}': {e}"))
    } else {
        trimmed.parse::<usize>().map_err(|e| format!("invalid number '{value}': {e}"))
    }
}

fn parse_options() -> Result<Options, String> {
    let mut args = env::args().skip(1);
    let mut firmware: Option<PathBuf> = None;
    let mut entry: Option<u32> = None;
    let mut entry_was_set = false;
    let mut range: Option<(usize, usize)> = None;
    let mut output: Option<PathBuf> = None;
    let mut generic_h8_300h = false;
    let mut expected_size: Option<usize> = None;
    let mut word_swap = true;
    let mut word_order_was_set = false;
    let mut cs1x_init_report = false;
    let mut h8_mode: Option<u8> = None;

    while let Some(arg) = args.next() {
        match arg.as_str() {
            "--firmware" | "-f" => {
                let value = args.next().ok_or_else(|| format!("{arg} requires a path"))?;
                firmware = Some(PathBuf::from(value));
            }
            "--generic-h8-300h" | "--generic-h8-3002" => {
                generic_h8_300h = true;
            }
            "--expected-size" => {
                let value = args.next()
                    .ok_or_else(|| "--expected-size requires a byte count".to_string())?;
                expected_size = Some(parse_number(&value)?);
            }
            "--word-order" => {
                let value = args.next()
                    .ok_or_else(|| "--word-order requires 'swap' or 'raw'".to_string())?;
                word_order_was_set = true;
                word_swap = match value.to_ascii_lowercase().as_str() {
                    "swap" => true,
                    "raw" => false,
                    _ => return Err("--word-order must be 'swap' or 'raw'".to_string()),
                };
            }
            "--cs1x-init-report" => {
                cs1x_init_report = true;
            }
            "--h8-mode" => {
                let value = args.next()
                    .ok_or_else(|| "--h8-mode requires 1, 2, 3 or 4".to_string())?;
                let parsed = parse_number(&value)?;
                if !(1..=4).contains(&parsed) {
                    return Err("--h8-mode must be 1, 2, 3 or 4".to_string());
                }
                h8_mode = Some(parsed as u8);
            }
            "--entry" => {
                let value = args.next()
                    .ok_or_else(|| "--entry requires an address or 'reset'".to_string())?;
                entry_was_set = true;
                if value.eq_ignore_ascii_case("reset") {
                    entry = None;
                } else {
                    let parsed = parse_number(&value)?;
                    if parsed > 0x00ff_ffff {
                        return Err("--entry must fit the 24-bit H8 address space".to_string());
                    }
                    entry = Some(parsed as u32);
                }
            }
            "--range" => {
                let value = args.next().ok_or_else(|| "--range requires START:END".to_string())?;
                let (start, end) = value.split_once(':')
                    .ok_or_else(|| "--range must be START:END (for example 0x8C7A:0x9200)".to_string())?;
                range = Some((parse_number(start)?, parse_number(end)?));
            }
            "--output" | "-o" => {
                let value = args.next().ok_or_else(|| format!("{arg} requires a path"))?;
                output = Some(PathBuf::from(value));
            }
            "--help" | "-h" => {
                print_help();
                std::process::exit(0);
            }
            other => return Err(format!("unknown argument '{other}'")),
        }
    }

    let firmware = firmware.ok_or_else(|| "--firmware PATH is required".to_string())?;
    if range.is_some() && entry_was_set {
        return Err("--entry cannot be combined with --range".to_string());
    }
    if cs1x_init_report && !generic_h8_300h {
        return Err("--cs1x-init-report is only valid with --generic-h8-3002".to_string());
    }
    if cs1x_init_report && range.is_some() {
        return Err("--cs1x-init-report cannot be combined with --range".to_string());
    }
    if cs1x_init_report && h8_mode.is_none() {
        return Err("--cs1x-init-report requires --h8-mode 1|2|3|4 after the board mode is measured".to_string());
    }
    if h8_mode.is_some() && !cs1x_init_report {
        return Err("--h8-mode is only valid with --cs1x-init-report".to_string());
    }

    if generic_h8_300h {
        if expected_size.is_none() {
            expected_size = Some(CS1X_IC15_ROM_BYTES);
        }
        let size = expected_size.unwrap();
        if size < 4 || size % 2 != 0 || size > H8_ADDRESS_SPACE_BYTES {
            return Err("--expected-size must be even, at least 4 bytes, and no larger than 16 MiB".to_string());
        }
    } else {
        if expected_size.is_some() {
            return Err("--expected-size is only valid with --generic-h8-300h".to_string());
        }
        if word_order_was_set {
            return Err("--word-order is only valid with --generic-h8-300h; the MU50 profile always word-swaps".to_string());
        }
    }

    Ok(Options {
        firmware, entry, range, output, generic_h8_300h, expected_size, word_swap,
        cs1x_init_report, h8_mode
    })
}

fn print_help() {
    println!(
        "Yamaha H8/300H static disassembler — MU50 and generic CS1x IC15 profiles\n\
         \n\
         MU50 v1.05 (strict fingerprint):\n\
           cs1x-h8-firmware-disasm --firmware xr174c0.ic7 [--output reset.asm]\n\
           cs1x-h8-firmware-disasm --firmware xr174c0.ic7 --entry 0x8C7A\n\
         \n\
         CS1x H8/3002 IC15 main ROM (generic 1-MiB H8/300H profile):\n\
           cs1x-h8-firmware-disasm --firmware CS1x_IC15.bin --generic-h8-3002\n\
           cs1x-h8-firmware-disasm --firmware CS1x_IC15.bin --generic-h8-3002 --word-order raw\n\
         \n\
         Generic options:\n\
           --expected-size 0x100000  expected image length (default: 1 MiB)\n\
           --word-order swap|raw     byte order inside each 16-bit word (default: swap)\n\
           --entry reset|ADDRESS     default follows the 24-bit reset vector\n\
           --range START:END         linear decode; can pass through embedded data\n\
         \n\
         Generic mode does not claim a known firmware identity or behavior. The report\n\
         records the actual CRC32/SHA-1; inspect both byte orders if the reset vector\n\
         does not land in the expected ROM range. No firmware or waveform ROM bytes\n\
         are written, patched, or redistributed."
    );
}

fn bytes_hex(bytes: &[u8]) -> String {
    bytes.iter().map(|b| format!("{b:02X}")).collect::<Vec<_>>().join(" ")
}

fn decode_instruction(image: &[u8], address: usize) -> Result<(usize, String), String> {
    let tail = image.get(address..)
        .ok_or_else(|| format!("address 0x{address:06X} is outside the image"))?;
    let decoded = isa::decode_insn(tail, TARGET, MODE)
        .map_err(|e| format!("H8 decode error at 0x{address:06X}: {e:?}"))?;
    let text = isa::disassemble_insn(decoded.insn, TARGET, MODE)
        .map_err(|e| format!("H8 formatting error at 0x{address:06X}: {e:?}"))?;
    Ok((decoded.len, text))
}

fn report_header(image_label: &str, word_order: &str, image_len: usize,
                 crc: u32, sha1: &str) -> String {
    format!(
        "; {image_label}\n\
         ; CPU decoder: H8/300H, Advanced mode (24-bit address space)\n\
         ; Image size: {image_len} bytes\n\
         ; Input byte order: {word_order}\n\
         ; Input CRC32: {crc:08X}\n\
         ; Input SHA-1: {sha1}\n"
    )
}

fn render_reachable(image: &[u8], entry: u32, header: &str) -> Result<String, String> {
    if entry & 1 != 0 {
        return Err(format!("H8 instruction entry 0x{entry:06X} is not word-aligned"));
    }
    if entry as usize >= image.len() {
        return Err(format!("entry 0x{entry:06X} is outside the ROM image"));
    }

    let addresses = analysis::reachable(image, entry, TARGET, MODE)
        .map_err(|e| format!(
            "conservative control-flow walk stopped at/near entry 0x{entry:06X}: {e:?}\n\
             Try --range START:END for a manually selected linear code region."
        ))?;

    let mut output = header.to_string();
    output.push_str(&format!(
        "; entry: 0x{entry:06X}\n\
         ; reachable instruction starts: {}\n\
         ; Calls are reported as references; callees are not recursively decoded by this command.\n\n",
        addresses.len()
    ));

    for address in addresses {
        let at = address as usize;
        let (len, assembly) = decode_instruction(image, at)?;
        let raw = &image[at..at + len];
        let refs = analysis::xrefs(image, at..at + len, TARGET, MODE).unwrap_or_default();
        let refs_text = if refs.is_empty() {
            String::new()
        } else {
            let details = refs.iter().map(|xref| {
                let kind = format!("{:?}", xref.kind).to_lowercase();
                match xref.to {
                    Some(to) => format!("{kind} 0x{to:06X}"),
                    None => format!("{kind} unresolved"),
                }
            }).collect::<Vec<_>>().join(", ");
            format!(" ; xref: {details}")
        };
        output.push_str(&format!(
            "{at:06X}: {:<17} {assembly}{refs_text}\n",
            bytes_hex(raw)
        ));
    }
    Ok(output)
}

fn render_linear(image: &[u8], start: usize, end: usize, header: &str) -> Result<String, String> {
    if start >= end || end > image.len() || start & 1 != 0 || end & 1 != 0 {
        return Err(format!(
            "invalid range 0x{start:06X}:0x{end:06X}; use an even start/end within 0x000000..0x{:06X}",
            image.len()
        ));
    }
    let mut output = header.to_string();
    output.push_str(&format!(
        "; linear decode range: 0x{start:06X}..0x{end:06X} (end exclusive)\n\
         ; WARNING: linear decoding does not distinguish code from embedded tables/data.\n\n"
    ));
    let mut pc = start;
    while pc < end {
        let tail = &image[pc..end];
        if let Some(len) = isa::insn_len(tail, TARGET, MODE) {
            if let Ok((decoded_len, assembly)) = decode_instruction(image, pc) {
                let bytes = &image[pc..pc + decoded_len];
                output.push_str(&format!(
                    "{pc:06X}: {:<17} {assembly}\n",
                    bytes_hex(bytes)
                ));
                pc += decoded_len;
            } else {
                let bytes = &image[pc..pc + len];
                output.push_str(&format!(
                    "{pc:06X}: {:<17} .insn ; valid length, semantic decoder gap\n",
                    bytes_hex(bytes)
                ));
                pc += len;
            }
        } else {
            let bytes = &image[pc..pc + 2];
            output.push_str(&format!(
                "{pc:06X}: {:<17} .word 0x{:02X}{:02X} ; unrecognized encoding or data\n",
                bytes_hex(bytes), bytes[0], bytes[1]
            ));
            pc += 2;
        }
    }
    Ok(output)
}

fn run() -> Result<(), String> {
    let options = parse_options()?;
    let raw = fs::read(&options.firmware)
        .map_err(|e| format!("cannot read {}: {e}", options.firmware.display()))?;
    let actual_crc = crc32(&raw);
    let actual_sha1 = sha1_hex(&raw);

    let (image, image_label, word_order) = if options.generic_h8_300h {
        let expected = options.expected_size.unwrap_or(CS1X_IC15_ROM_BYTES);
        validate_generic_h8_300h_rom(&raw, expected)?;
        let decoded = if options.word_swap {
            swap_16bit_words(&raw)?
        } else {
            raw.clone()
        };
        (
            decoded,
            "Generic CS1x IC15 Main ROM profile (H8/3002; identity not verified)".to_string(),
            if options.word_swap { "word-swapped" } else { "raw byte order" }
        )
    } else {
        validate_mu50_v105_rom(&raw)?;
        (
            swap_16bit_words(&raw)?,
            "MU50 v1.05 host ROM (H8/3003, fingerprint verified)".to_string(),
            "word-swapped (MAME ROM_LOAD16_WORD_SWAP)"
        )
    };

    let header = report_header(
        &image_label, word_order, raw.len(), actual_crc, &actual_sha1
    );

    let report = if let Some((start, end)) = options.range {
        render_linear(&image, start, end, &header)?
    } else {
        let entry = match options.entry {
            Some(address) => address,
            None => reset_vector(&image)?,
        };
        if entry as usize >= image.len() {
            return Err(format!(
                "reset/entry address 0x{entry:06X} is outside the {}-byte image",
                image.len()
            ));
        }
        render_reachable(&image, entry, &header)?
    };

    match options.output {
        Some(path) => {
            if let Some(parent) = path.parent() {
                if !parent.as_os_str().is_empty() {
                    fs::create_dir_all(parent)
                        .map_err(|e| format!("cannot create output directory {}: {e}", parent.display()))?;
                }
            }
            fs::write(&path, report.as_bytes())
                .map_err(|e| format!("cannot write {}: {e}", path.display()))?;
            eprintln!(
                "Wrote {} bytes of disassembly to {} (CRC32={actual_crc:08X}, SHA-1={actual_sha1})",
                report.len(),
                path.display()
            );
        }
        None => {
            let stdout = io::stdout();
            let mut writer = io::BufWriter::new(stdout.lock());
            writer.write_all(report.as_bytes()).map_err(|e| format!("stdout write failed: {e}"))?;
        }
    }
    Ok(())
}

fn main() {
    if let Err(error) = run() {
        eprintln!("error: {error}");
        std::process::exit(2);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn swaps_each_16_bit_rom_word() {
        assert_eq!(
            swap_16bit_words(&[0x12, 0x34, 0x56, 0x78]).unwrap(),
            vec![0x34, 0x12, 0x78, 0x56]
        );
    }

    #[test]
    fn advanced_mode_decodes_known_h8_instruction() {
        let bytes = [0x0c, 0x89];
        let decoded = isa::decode_insn(&bytes, TARGET, MODE).unwrap();
        assert_eq!(decoded.len, 2);
        assert!(isa::disassemble_insn(decoded.insn, TARGET, MODE).is_ok());
    }

    #[test]
    fn reads_24_bit_reset_vector() {
        let image = [0x00, 0x00, 0x8c, 0x7a, 0x00, 0x00];
        assert_eq!(reset_vector(&image).unwrap(), 0x008c7a);
    }

    #[test]
    fn strict_mu50_rom_fingerprint_rejects_unknown_image() {
        assert!(validate_mu50_v105_rom(&vec![0; MU50_ROM_BYTES]).is_err());
    }

    #[test]
    fn generic_cs1x_profile_accepts_one_megabyte_h8_rom() {
        let image = vec![0; CS1X_IC15_ROM_BYTES];
        assert!(validate_generic_h8_300h_rom(&image, CS1X_IC15_ROM_BYTES).is_ok());
    }

    #[test]
    fn generic_profile_rejects_wrong_size_and_odd_length() {
        assert!(validate_generic_h8_300h_rom(&[0; 64], CS1X_IC15_ROM_BYTES).is_err());
        assert!(validate_generic_h8_300h_rom(&[0; 5], 5).is_err());
    }

    #[test]
    fn reachable_walker_handles_simple_returning_function() {
        let image = [0x0c, 0x89, 0x54, 0x70];
        let reachable = analysis::reachable(&image, 0, TARGET, MODE).unwrap();
        assert_eq!(reachable, vec![0, 2]);
    }

    #[test]
    fn linear_decode_rejects_odd_or_out_of_bounds_ranges() {
        let image = [0x00, 0x00, 0x54, 0x70];
        let header = report_header("test", "raw", image.len(), 0, "test");
        assert!(render_linear(&image, 1, 4, &header).is_err());
        assert!(render_linear(&image, 0, 6, &header).is_err());
    }
}
