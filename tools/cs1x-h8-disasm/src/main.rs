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
                if parsed != 3 && parsed != 4 {
                    return Err("--h8-mode must be 3 or 4 for the H8/300H Advanced-mode startup scan".to_string());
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
        return Err("--cs1x-init-report requires --h8-mode 3|4 after the board mode is measured".to_string());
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
         --cs1x-init-report scans the reset path/direct callees for P8DDR/ABWCR; --h8-mode 1|2|3|4 is required after measuring the board.\n\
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

#[derive(Debug, Clone, PartialEq, Eq)]
struct RegisterReference {
    instruction_address: u32,
    effective_address: u32,
    register_name: &'static str,
    access: &'static str,
    raw_address_value: u32,
    address_bits: u8,
    immediate_value: Option<u32>,
    assembly: String,
}

fn effective_absolute_address(raw: u32, bits: u8, h8_mode: u8) -> Option<u32> {
    let extended = match bits {
        8 => 0x00ff_ff00 | (raw & 0xff),
        16 => {
            let value = raw & 0xffff;
            if value & 0x8000 != 0 {
                0x00ff_0000 | value
            } else {
                value
            }
        }
        24 => raw & 0x00ff_ffff,
        _ => return None,
    };

    let address_mask = match h8_mode {
        1 | 2 => 0x000f_ffff,
        3 | 4 => 0x00ff_ffff,
        _ => return None,
    };
    Some(extended & address_mask)
}

fn watched_register_name(address: u32) -> Option<&'static str> {
    match address {
        0x000f_ffcd | 0x00ff_ffcd => Some("P8DDR"),
        0x000f_ffcf | 0x00ff_ffcf => Some("P8DR"),
        0x000f_ffec | 0x00ff_ffec => Some("ABWCR"),
        _ => None,
    }
}

fn classify_register_access(mnemonic: &str, operand_index: usize) -> &'static str {
    match mnemonic {
        "MOV" => match operand_index {
            0 => "read",
            1 => "write",
            _ => "unclassified",
        },
        "BSET" | "BCLR" | "BCHG" | "BAND" | "BOR" | "BXOR"
        | "AND" | "OR" | "XOR" | "ADD" | "SUB" | "ADDS" | "SUBS" => {
            if operand_index == 1 {
                "read-modify-write"
            } else {
                "unclassified"
            }
        }
        "INC" | "DEC" | "NOT" | "NEG" | "SHAL" | "SHAR" | "SHLL" | "SHLR"
        | "ROTL" | "ROTR" | "ROTCL" | "ROTCR" | "ROTXL" | "ROTXR" => {
            if operand_index == 0 {
                "read-modify-write"
            } else {
                "unclassified"
            }
        }
        "CMP" | "BTST" => "read",
        _ => "unclassified",
    }
}

fn register_references_for_instruction(
    instruction_address: u32,
    instruction: Insn,
    h8_mode: u8,
) -> Vec<RegisterReference> {
    let mut references = Vec::new();
    let assembly = isa::disassemble_insn(instruction, TARGET, MODE)
        .unwrap_or_else(|_| format!("{instruction:?}"));

    for (operand_index, operand) in instruction.operands.iter().enumerate() {
        let (raw_address_value, address_bits) = match operand {
            Operand::Address(Ea::Absolute { value, bits }) => (*value, *bits),
            _ => continue,
        };

        let Some(effective_address) =
            effective_absolute_address(raw_address_value, address_bits, h8_mode)
        else {
            continue;
        };
        let Some(register_name) = watched_register_name(effective_address) else {
            continue;
        };

        let immediate_value = instruction.operands.iter().find_map(|candidate| {
            if let Operand::Immediate { value, .. } = candidate {
                Some(*value)
            } else {
                None
            }
        });

        references.push(RegisterReference {
            instruction_address,
            effective_address,
            register_name,
            access: classify_register_access(instruction.mnemonic, operand_index),
            raw_address_value,
            address_bits,
            immediate_value,
            assembly: assembly.clone(),
        });
    }

    references
}

fn reachable_addresses_with_direct_calls(
    image: &[u8],
    entry: u32,
) -> Result<(Vec<u32>, usize, Vec<String>), String> {
    const MAX_FUNCTIONS: usize = 4096;

    let mut pending_functions = VecDeque::from([entry]);
    let mut visited_functions = HashSet::new();
    let mut instruction_addresses = BTreeSet::new();
    let mut warnings = Vec::new();

    while let Some(function_entry) = pending_functions.pop_front() {
        if !visited_functions.insert(function_entry) {
            continue;
        }
        if visited_functions.len() > MAX_FUNCTIONS {
            return Err(format!(
                "direct-call walk exceeded the safety limit of {MAX_FUNCTIONS} functions"
            ));
        }
        if function_entry & 1 != 0 || function_entry as usize >= image.len() {
            warnings.push(format!(
                "skipped invalid/out-of-image call target 0x{function_entry:06X}"
            ));
            continue;
        }

        let reachable = analysis::reachable(image, function_entry, TARGET, MODE)
            .map_err(|e| format!(
                "control-flow walk failed at function 0x{function_entry:06X}: {e:?}"
            ))?;

        for address in reachable {
            instruction_addresses.insert(address);
            let at = address as usize;
            let tail = image.get(at..)
                .ok_or_else(|| format!("instruction 0x{address:06X} is outside the image"))?;
            let decoded = isa::decode_insn(tail, TARGET, MODE)
                .map_err(|e| format!("decode failed at 0x{address:06X}: {e:?}"))?;
            let end = at + decoded.len;
            if end > image.len() {
                return Err(format!("instruction at 0x{address:06X} extends beyond the image"));
            }

            match analysis::xrefs(image, at..end, TARGET, MODE) {
                Ok(references) => {
                    for reference in references {
                        if reference.kind != analysis::XrefKind::Call {
                            continue;
                        }
                        if let Some(target) = reference.to {
                            if target & 1 == 0 && (target as usize) < image.len() {
                                if !visited_functions.contains(&target) {
                                    pending_functions.push_back(target);
                                }
                            } else {
                                warnings.push(format!(
                                    "call at 0x{:06X} targets 0x{target:06X}, outside the supplied ROM or not word-aligned",
                                    reference.from
                                ));
                            }
                        } else {
                            warnings.push(format!(
                                "unresolved indirect/trap call at 0x{:06X}; callee not scanned",
                                reference.from
                            ));
                        }
                    }
                }
                Err(error) => warnings.push(format!(
                    "could not inspect call references at 0x{address:06X}: {error:?}"
                )),
            }
        }
    }

    Ok((
        instruction_addresses.into_iter().collect(),
        visited_functions.len(),
        warnings,
    ))
}

fn render_cs1x_init_register_report(
    image: &[u8],
    entry: u32,
    h8_mode: u8,
) -> Result<String, String> {
    let (addresses, function_count, warnings) =
        reachable_addresses_with_direct_calls(image, entry)?;
    let mut references = Vec::new();

    for address in &addresses {
        let at = *address as usize;
        let tail = image.get(at..)
            .ok_or_else(|| format!("instruction 0x{address:06X} is outside the image"))?;
        let decoded = isa::decode_insn(tail, TARGET, MODE)
            .map_err(|e| format!("decode failed at 0x{address:06X}: {e:?}"))?;
        references.extend(register_references_for_instruction(
            *address, decoded.insn, h8_mode
        ));
    }

    references.sort_by_key(|item| (item.instruction_address, item.register_name));

    let (p8ddr, abwcr) = match h8_mode {
        1 | 2 => ("0x0FFFCD", "0x0FFFEC"),
        3 | 4 => ("0xFFFFCD", "0xFFFFEC"),
        _ => unreachable!("validated H8 mode"),
    };

    let mut output = String::new();
    output.push_str("; CS1x H8/3002 startup register-reference report\n");
    output.push_str(&format!("; Assumed/measured H8 mode: {h8_mode}\n"));
    output.push_str(&format!("; Reset entry: 0x{entry:06X}\n"));
    output.push_str(&format!("; Direct-call functions scanned: {function_count}\n"));
    output.push_str(&format!("; Reachable instruction starts scanned: {}\n", addresses.len()));
    output.push_str(&format!("; P8DDR effective address: {p8ddr} (low 16 bits FFCD)\n"));
    output.push_str(&format!("; ABWCR effective address: {abwcr} (low 16 bits FFEC)\n"));
    output.push_str("; MOV source/destination and common read-modify-write forms are classified; other forms are marked unclassified.\n");
    output.push_str("; Absolute references only: indirect/indexed accesses and dataflow through runtime pointers are not resolved.\n");
    output.push_str("; This is a static reference report, not proof that every listed instruction executes.\n\n");

    if references.is_empty() {
        output.push_str("No direct absolute references to P8DDR, P8DR or ABWCR were found in the scanned reset/call paths.\n");
    } else {
        for item in references {
            let immediate = item.immediate_value
                .map(|value| format!(" immediate=0x{value:X}"))
                .unwrap_or_default();
            output.push_str(&format!(
                "{:06X}: {:<7} {:<18} raw=@0x{:X}:{}{}  {}\n",
                item.instruction_address,
                item.register_name,
                item.access,
                item.raw_address_value,
                item.address_bits,
                immediate,
                item.assembly
            ));
        }
    }

    if !warnings.is_empty() {
        output.push_str("\n; Call-walk limitations:\n");
        for warning in warnings {
            output.push_str(&format!("; {warning}\n"));
        }
    }

    Ok(output)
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
        let disassembly = render_reachable(&image, entry, &header)?;
        if options.cs1x_init_report {
            let mode = options.h8_mode
                .ok_or_else(|| "--cs1x-init-report requires --h8-mode 3|4".to_string())?;
            let register_report = render_cs1x_init_register_report(&image, entry, mode)?;
            format!("{disassembly}\n\n{register_report}")
        } else {
            disassembly
        }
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
    fn absolute_short_addresses_resolve_to_mode_specific_internal_register_windows() {
        assert_eq!(effective_absolute_address(0xffcd, 16, 1), Some(0x0fffcd));
        assert_eq!(effective_absolute_address(0xffcd, 16, 3), Some(0xffffcd));
        assert_eq!(effective_absolute_address(0x00cd, 8, 3), Some(0xffffcd));
        assert_eq!(effective_absolute_address(0xffec, 16, 4), Some(0xffffec));
        assert_eq!(effective_absolute_address(0x00ec, 8, 4), Some(0xffffec));
        assert_eq!(effective_absolute_address(0x1234, 16, 3), Some(0x001234));
        assert_eq!(effective_absolute_address(0x8000, 16, 3), Some(0xff8000));
        assert_eq!(effective_absolute_address(0x1234, 12, 3), None);
    }

    #[test]
    fn detects_immediate_mov_write_to_p8ddr_and_abwcr() {
        let p8ddr_store = Insn::new(
            "MOV",
            Some(isa::insn::Size::Byte),
            [
                Operand::Immediate { value: 0xfe, bits: 8 },
                Operand::Address(Ea::Absolute { value: 0xffcd, bits: 16 }),
                Operand::None,
            ],
        );
        let p8ddr_refs = register_references_for_instruction(0x120, p8ddr_store, 3);
        assert_eq!(p8ddr_refs.len(), 1);
        assert_eq!(p8ddr_refs[0].register_name, "P8DDR");
        assert_eq!(p8ddr_refs[0].effective_address, 0xffffcd);
        assert_eq!(p8ddr_refs[0].access, "write");
        assert_eq!(p8ddr_refs[0].immediate_value, Some(0xfe));
        assert_eq!(p8ddr_refs[0].raw_address_value, 0xffcd);
        assert_eq!(p8ddr_refs[0].address_bits, 16);

        let abwcr_store = Insn::new(
            "MOV",
            Some(isa::insn::Size::Byte),
            [
                Operand::Immediate { value: 0xfd, bits: 8 },
                Operand::Address(Ea::Absolute { value: 0xffec, bits: 16 }),
                Operand::None,
            ],
        );
        let abwcr_refs = register_references_for_instruction(0x124, abwcr_store, 3);
        assert_eq!(abwcr_refs.len(), 1);
        assert_eq!(abwcr_refs[0].register_name, "ABWCR");
        assert_eq!(abwcr_refs[0].effective_address, 0xffffec);
        assert_eq!(abwcr_refs[0].access, "write");
        assert_eq!(abwcr_refs[0].immediate_value, Some(0xfd));
    }

    #[test]
    fn classifies_p8ddr_bit_update_as_read_modify_write() {
        let set_cs1 = Insn::new(
            "BSET",
            None,
            [
                Operand::Immediate { value: 3, bits: 3 },
                Operand::Address(Ea::Absolute { value: 0x00cd, bits: 8 }),
                Operand::None,
            ],
        );
        let references = register_references_for_instruction(0x200, set_cs1, 4);
        assert_eq!(references.len(), 1);
        assert_eq!(references[0].register_name, "P8DDR");
        assert_eq!(references[0].effective_address, 0xffffcd);
        assert_eq!(references[0].access, "read-modify-write");
        assert_eq!(references[0].immediate_value, Some(3));
    }

    #[test]
    fn detects_register_read_from_abwcr() {
        let read_abwcr = Insn::new(
            "MOV",
            Some(isa::insn::Size::Byte),
            [
                Operand::Address(Ea::Absolute { value: 0xffec, bits: 16 }),
                Operand::Register(isa::insn::Reg::Byte(0)),
                Operand::None,
            ],
        );
        let references = register_references_for_instruction(0x300, read_abwcr, 3);
        assert_eq!(references.len(), 1);
        assert_eq!(references[0].register_name, "ABWCR");
        assert_eq!(references[0].access, "read");
        assert_eq!(references[0].effective_address, 0xffffec);
    }

    #[test]
    fn linear_decode_rejects_odd_or_out_of_bounds_ranges() {
        let image = [0x00, 0x00, 0x54, 0x70];
        let header = report_header("test", "raw", image.len(), 0, "test");
        assert!(render_linear(&image, 1, 4, &header).is_err());
        assert!(render_linear(&image, 0, 6, &header).is_err());
    }
}
