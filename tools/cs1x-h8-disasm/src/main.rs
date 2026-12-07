use h8_asm::{analysis, isa, Mode, Target};
use sha1::{Digest, Sha1};
use std::env;
use std::fs;
use std::io::{self, Write};
use std::path::PathBuf;

const ROM_BYTES: usize = 512 * 1024;
const ROM_CRC32: u32 = 0x9025_20A4;
const ROM_SHA1: &str = "9ca892920598f9fdf08544dac4c0e54e7d46ee3c";
const TARGET: Target = Target::H8_300H;
const MODE: Mode = Mode::Advanced;

#[derive(Debug)]
struct Options {
    firmware: PathBuf,
    entry: Option<u32>,
    range: Option<(usize, usize)>,
    output: Option<PathBuf>,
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
    if raw.len() != ROM_BYTES {
        return Err(format!(
            "expected a 512-KiB MU50 v1.05 program ROM, got {} bytes",
            raw.len()
        ));
    }
    let actual_crc = crc32(raw);
    if actual_crc != ROM_CRC32 {
        return Err(format!(
            "firmware CRC32 mismatch: expected {ROM_CRC32:08X}, got {actual_crc:08X}"
        ));
    }
    let actual_sha1 = sha1_hex(raw);
    if actual_sha1 != ROM_SHA1 {
        return Err(format!(
            "firmware SHA-1 mismatch: expected {ROM_SHA1}, got {actual_sha1}"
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

    while let Some(arg) = args.next() {
        match arg.as_str() {
            "--firmware" | "-f" => {
                let value = args.next().ok_or_else(|| format!("{arg} requires a path"))?;
                firmware = Some(PathBuf::from(value));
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
    Ok(Options { firmware, entry, range, output })
}

fn print_help() {
    println!(
        "CS1x research tool — MU50 v1.05 H8/3003 static disassembler\n\
         \n\
         Usage:\n\
           cs1x-h8-firmware-disasm --firmware xr174c0.ic7 [--output reset.asm]\n\
           cs1x-h8-firmware-disasm --firmware xr174c0.ic7 --entry 0x8C7A\n\
           cs1x-h8-firmware-disasm --firmware xr174c0.ic7 --range 0x8C7A:0x9200\n\
         \n\
         The input must match the known MU50 v1.05 512-KiB ROM fingerprint.\n\
         Default mode follows recognized code reachable from the reset vector.\n\
         --range performs a linear decode of a selected region and may cross data.\n\
         ROM bytes are word-swapped before decoding, matching MAME's H8 ROM load.\n\
         No firmware or waveform ROM bytes are written or modified."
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

fn render_reachable(image: &[u8], entry: u32) -> Result<String, String> {
    if entry & 1 != 0 {
        return Err(format!("H8 instruction entry 0x{entry:06X} is not word-aligned"));
    }
    if entry as usize >= image.len() {
        return Err(format!("entry 0x{entry:06X} is outside the 512-KiB program ROM"));
    }

    let addresses = analysis::reachable(image, entry, TARGET, MODE)
        .map_err(|e| format!(
            "conservative control-flow walk stopped at/near reset entry 0x{entry:06X}: {e:?}\n\
             Try --range START:END for a manually selected linear code region."
        ))?;

    let mut output = String::new();
    output.push_str(&format!(
        "; MU50 v1.05 H8/3003 / H8-300H advanced-mode disassembly\n\
         ; ROM address space: 24-bit, image base 0x000000\n\
         ; entry: 0x{entry:06X}\n\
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

fn render_linear(image: &[u8], start: usize, end: usize) -> Result<String, String> {
    if start >= end || end > image.len() || start & 1 != 0 || end & 1 != 0 {
        return Err(format!(
            "invalid range 0x{start:06X}:0x{end:06X}; use an even start/end within 0x000000..0x{:06X}",
            image.len()
        ));
    }
    let mut output = String::new();
    output.push_str(&format!(
        "; MU50 v1.05 H8/3003 / H8-300H advanced-mode linear decode\n\
         ; range: 0x{start:06X}..0x{end:06X} (end exclusive)\n\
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
    validate_mu50_v105_rom(&raw)?;
    let image = swap_16bit_words(&raw)?;
    let reset = reset_vector(&image)?;
    if reset & 1 != 0 || reset as usize >= image.len() {
        return Err(format!("reset vector 0x{reset:06X} is not a valid ROM instruction address"));
    }

    let report = if let Some((start, end)) = options.range {
        render_linear(&image, start, end)?
    } else {
        render_reachable(&image, options.entry.unwrap_or(reset))?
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
                "Wrote {} bytes of disassembly to {} (CRC32={ROM_CRC32:08X}, SHA-1={ROM_SHA1})",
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
    fn strict_rom_fingerprint_rejects_unknown_image() {
        assert!(validate_mu50_v105_rom(&vec![0; ROM_BYTES]).is_err());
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
        assert!(render_linear(&image, 1, 4).is_err());
        assert!(render_linear(&image, 0, 6).is_err());
    }
}
