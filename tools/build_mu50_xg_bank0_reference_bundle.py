#!/usr/bin/env python3
"""Build a hypothesis-only MU50 v1.05 XG Bank 0 audition RuntimeBundle.

The output combines user-supplied MU50 Wave ROM bytes and metadata derived from
its v1.05 firmware. It is never a CS1x factory map and is not a verified runtime.
No ROM image is written into this repository by the tool.
"""
from __future__ import annotations
import argparse, hashlib, json, pathlib, zipfile, zlib

ROM_SIZE=512*1024
ROM_CRC=0x902520A4
ROM_SHA1="9ca892920598f9fdf08544dac4c0e54e7d46ee3c"
WAVE_SIZE=4*1024*1024
WAVE_CRC=0x4261C0BC
WAVE_SHA1="5286b933976f9e3a9ca82523b8d591b616cf9479"
WAVE2_SIZE=512*1024
OV,OP,OS,OR=323584,425734,460774,479030
NV,NP,NS,NW=743,128,1141,247
PROFILE=(0x27,0xff,0,0,0x80,0,0xff,0,0x03,0x10,0xff,0,0xff,0xff,0,0)

class BundleError(ValueError): pass
def crc32(b): return zlib.crc32(b)&0xffffffff
def sha1(b): return hashlib.sha1(b).hexdigest()
def u16(b,p): return (b[p]<<8)|b[p+1]
def s8(x): return x-256 if x&0x80 else x

def normalize_rom(raw):
    if len(raw)!=ROM_SIZE or crc32(raw)!=ROM_CRC or sha1(raw)!=ROM_SHA1:
        raise BundleError("input is not the verified MU50 v1.05 xr174c0.ic7 image")
    out=bytearray(raw)
    for p in range(0,len(out),2): out[p],out[p+1]=out[p+1],out[p]
    return bytes(out)

def sample_window(attack,loop,control):
    code=(control>>6)&3
    frac=(control&0x3f) if code!=3 else 0
    if loop>0:
        first=-attack if attack else 0
        last=loop-1+(1 if frac else 0)
    elif attack>0: first,last=-attack,-1
    else: first=last=0
    if code==0: return first*2,(last+2)*2
    if code==2: return first,last+2
    if code==3: return (1-attack if attack else 1),last+2
    def bnd(n):
        base=(n//4)*6
        return ((base,base+4),(base,base+6),(base+2,base+6),(base+4,base+8))[n&3]
    windows=[]
    for residue in range(4):
        first_r=first+((residue-(first&3))&3)
        last_r=last-((last-residue)&3)
        if first_r<=last_r:
            windows.append(bnd(first_r))
            if first_r!=last_r: windows.append(bnd(last_r))
    if not windows: windows.append(bnd(first))
    return min(x[0] for x in windows),max(x[1] for x in windows)

def sample_data_span(anchor, attack, loop, control):
    start_rel, end_rel = sample_window(attack, loop, control)
    read_start = anchor + start_rel
    read_end = anchor + end_rel
    # Runtime metadata requires the loop anchor to be inside the encoded
    # span. Compressed8 starts reading at anchor+1, so keep the anchor guard
    # byte in dataAddress/encodedByteLength rather than starting after it.
    data_address = min(anchor, read_start)
    if data_address < 0 or read_end <= data_address:
        raise BundleError("sample descriptor produces an invalid encoded data span")
    return data_address, read_end - data_address, anchor, read_start, read_end


def parse_voice_tables(d):
    voices=[]; starts=[]; pos=OV
    for vi in range(NV):
        if pos+10>len(d): raise BundleError("voice header exceeds firmware")
        flags=d[pos+1]
        if flags not in (1,3): raise BundleError(f"unsupported element switch at voice {vi}")
        starts.append(pos-OV)
        name=d[pos+2:pos+10].decode("ascii","replace").strip(" \x00") or f"Voice{vi+1:03d}"
        elements=[]
        for ei in range(flags.bit_length()):
            p=pos+10+ei*80
            e=d[p:p+80]
            elements.append({
                "index":ei,"wave":(e[0]<<7)|e[1],
                "key_low":e[2],"key_high":e[3],
                "velocity_low":e[4],"velocity_high":e[5],
                "note_shift":e[15]-64,"detune":e[16]-64
            })
        voices.append({"name":name,"elements":elements})
        pos+=10+flags.bit_length()*80
    if pos!=OP: raise BundleError(f"voice table ends at 0x{pos:X}, expected 0x{OP:X}")
    by_offset={offset:i for i,offset in enumerate(starts)}
    bank0=[]
    for pc in range(NP):
        relative=u16(d,OP+pc*2)*2
        if relative not in by_offset: raise BundleError(f"Bank 0 PC {pc} has invalid voice pointer")
        bank0.append(by_offset[relative])
    return voices,bank0

def parse_samples(d):
    descriptors=[]
    for i in range(NS):
        r=d[OS+i*16:OS+(i+1)*16]
        descriptors.append({
            "index":i,"raw":r,"format":r[12]>>6,"control":r[12],
            "attack":u16(r,4),"loop":u16(r,7),
            "anchor":int.from_bytes(r[9:12],"big"),
            "root":r[1],"fine":s8(r[2]),
            "key_low":r[14],"key_high":127 if r[15]==0xff else r[15]
        })
    pointers=[u16(d,OR+i*2) for i in range(NW)]
    if pointers[-1]//16!=NS: raise BundleError("unexpected Wave ID terminal sentinel")
    sets=[]
    for wi in range(NW-1):
        start=pointers[wi]//16
        end=(pointers[wi+1]//16) if wi<NW-2 else NS
        if start>end or end>NS: raise BundleError(f"invalid Wave ID {wi} sample span")
        sets.append(list(range(start,end)))
    return descriptors,sets

def packet(data,high,middle,low):
    body=[len(data),high,middle,low,*data]
    if len(data)>127 or any(x<0 or x>127 for x in data):
        raise BundleError("SysEx data must be 7-bit")
    return bytes([0xf0,0x43,0x00,0x4b,0x00,*body,(-sum(body))&0x7f,0xf7])

def performance_bank(voices,bank0):
    result=bytearray()
    for slot,voice_index in enumerate(bank0):
        name=voices[voice_index]["name"].encode("ascii","replace")[:8].ljust(8,b" ")
        common=[0x40]*0x2e; common[:8]=name
        common[8]=0x12; common[9]=0x64
        common[41:46]=[0,0x65,0x09,0x07,0x01]
        fx=[0]*0x15
        fx[0:6]=[1,0,0x41,0,5,0]; fx[19:21]=[0x40,0x30]
        controls=[0x40]*9
        controls[0:4]=[0x40,0x0a,0,0x42]; controls[7:9]=[1,0x32]
        result.extend(packet(common,0x70,slot,0))
        result.extend(packet(fx,0x70,slot,0x30))
        result.extend(packet(controls,0x70,slot,0x50))
        for layer in range(4):
            data=[0x40]*0x29
            data[0:8]=[0,0,slot if layer==0 else 0,1,0x40,0x08,0,0x64]
            # PerformanceLayer noteLimitLow/high are payload bytes 11/12.
            # The generic 0x40 fill used to leave both at MIDI note 64,
            # which made every generated program respond to exactly one key.
            # XG Bank 0 audition layers must span the full MIDI keyboard.
            data[11]=0
            data[12]=127
            data[22]=1 if layer==0 else 0
            data[27:32]=[1,0x7f,0x40,0x40,3]
            data[35]=0x40; data[40]=0x40
            result.extend(packet(data,0x71+layer,slot,0))
    if len(result)!=128*317: raise BundleError("generated Performance bank has wrong byte length")
    return bytes(result)

def build(input_zip,output,*,dsp_preview='off',dsp_preview_mix=28):
    if dsp_preview not in ("off","room","hall","chorus","hall_chorus"):
        raise BundleError("DSP preview must be off, room, hall, chorus or hall_chorus")
    if not 0 <= dsp_preview_mix <= 60:
        raise BundleError("DSP preview mix must be in 0..60 percent")
    with zipfile.ZipFile(input_zip) as archive:
        needed={"xr174c0.ic7","xq057c0.ic18","xq058c0.ic19"}
        if not needed.issubset(set(archive.namelist())):
            raise BundleError("ZIP must contain xr174c0.ic7, xq057c0.ic18 and xq058c0.ic19")
        archive_firmware=archive.read("xr174c0.ic7")
        firmware=normalize_rom(archive_firmware)
        wave1=archive.read("xq057c0.ic18")+archive.read("xq058c0.ic19")
    if len(wave1)!=WAVE_SIZE or crc32(wave1)!=WAVE_CRC or sha1(wave1)!=WAVE_SHA1:
        raise BundleError("ordered MU50 Wave ROM pair does not match known 4-MiB XR709A00 reference")
    voices,bank0=parse_voice_tables(firmware)
    descriptors,sets=parse_samples(firmware)
    output.mkdir(parents=True,exist_ok=True)
    (output/"wave1.bin").write_bytes(wave1)
    # IC21 is a physical 4-Mbit / 512-KiB Wave ROM, but no byte dump is
    # available. Do not fabricate an all-0xFF file and call it a ROM image.
    (output/"performance.syx").write_bytes(performance_bank(voices,bank0))

    used_samples=set(); zones=[]
    for pc,voice_index in enumerate(bank0):
        for element in voices[voice_index]["elements"]:
            wave_id=element["wave"]
            if wave_id>=len(sets): raise BundleError(f"invalid Wave ID {wave_id}")
            for sample_index in sets[wave_id]:
                s=descriptors[sample_index]
                low=max(element["key_low"],s["key_low"])
                high=min(element["key_high"],s["key_high"])
                if low>high: continue
                if s["format"] not in (0,1,2,3): continue
                data_address, encoded_length, anchor, read_start, end = sample_data_span(
                    s["anchor"], s["attack"], s["loop"], s["control"])
                if read_start<0 or end>WAVE_SIZE or encoded_length<=0:
                    raise BundleError(f"descriptor {sample_index} span [{data_address:#x},{end:#x}) is outside Wave ROM1")
                if s["root"]>127: raise BundleError(f"descriptor {sample_index} root key is not a MIDI note")
                used_samples.add(sample_index)
                sample_id=f"mu50-bank0-sample-{sample_index:04d}"
                root=max(0,min(127,s["root"]-element["note_shift"]))
                fine=s["fine"]+element["detune"]
                zone_id=f"mu50-xg0-p{pc+1:03d}-e{element['index']}-s{sample_index:04d}"
                zone_source=(f"MU50 v1.05 XG Bank0 PC {pc} {voices[voice_index]['name']} element "
                             f"{element['index']} / Wave ID {wave_id} descriptor {sample_index}; hypothesis")
                fields=[zone_id,"0","0",str(pc+1),str(low),str(high),
                        str(element["velocity_low"]),str(element["velocity_high"]),
                        str(root),str(fine),"0x0800",sample_id,"hypothesis",zone_source,
                        "hypothesis","provisional dry profile; not a recovered Yamaha per-voice control profile"]
                fields += [f"0x{x:02X}" for x in PROFILE]
                fields += [str(element["index"])]
                zones.append("|".join(fields))
    samples=[]
    for i in sorted(used_samples):
        s=descriptors[i]
        data_address, encoded_length, anchor, read_start, end = sample_data_span(
            s["anchor"], s["attack"], s["loop"], s["control"])
        fmt=("pcm16","pcm12","pcm8","compressed8")[s["format"]]
        source=f"MU50 v1.05 descriptor {i}; ordered MU50 Wave ROM pair/MU10 XR709A00 reference; not CS1x verified"
        samples.append("|".join([
            f"mu50-bank0-sample-{i:04d}",f"MU50 descriptor {i}",f"0x{data_address:06X}",
            f"0x{encoded_length:X}",f"0x{anchor:06X}",str(s["attack"]),str(s["loop"]),
            fmt,f"0x{s['control']:02X}","hypothesis",source
        ]))
    (output/"samples.psv").write_text(
        "# MU50 v1.05 XG Bank 0 descriptors; hypothesis only.\n"
        "# id|name|data address|encoded bytes|anchor|pre-loop|loop|format|format byte|evidence|source\n"+
        "\n".join(samples)+"\n",encoding="utf-8")
    (output/"voices.psv").write_text(
        "# MU50 v1.05 XG Normal Bank 0, 128 programs; provisional control bytes.\n"
        "# id|bank MSB|bank LSB|program|key low|key high|velocity low|velocity high|root key|fine tune cents|root pitch|sample ID|zone evidence|zone source|control evidence|control source|r0..r15|element index\n"+
        "\n".join(zones)+"\n",encoding="utf-8")
    (output/"runtime.ini").write_text(
        "format=CS1X_RUNTIME_BUNDLE_V3\n"
        "wave_rom_1=wave1.bin\n"
        f"wave_rom_1_crc32=0x{crc32(wave1):08X}\n"
        "wave_rom_2=NO_DUMP\n"
        "wave_rom_2_crc32=NO_DUMP\n"
        "performance=performance.syx\nwave_windows=wave_windows.psv\nsamples=samples.psv\nvoices=voices.psv\n"
        "release_by_layer=0x35,0x35,0x35,0x35\n"
        "release_by_part="+",".join(["0x35"]*16)+"\n"
        + ("" if dsp_preview == "off" else
           f"dsp_preview={dsp_preview}\n"
           f"dsp_preview_mix={dsp_preview_mix}\n"
           "dsp_preview_provenance=software_preview_post_swp00_not_native_meg\n"),
        encoding="utf-8")
    (output/"wave_windows.psv").write_text(
        "# Hypothesis only; IC20 bus base/CE not traced.\n"
        "# chip|busBase|chipOffset|length|evidence|sourceNote\n"
        "wave1|0x000000|0x000000|0x400000|hypothesis|MU50 Wave ROM pair matches XR709A00 candidate; CS1x bus mapping unverified\n",
        encoding="utf-8")
    manifest={
        "status":"experimental MU50 v1.05 XG Normal Bank 0 reference bundle; hypothesis only",
        "programs":128,"voice_zones":len(zones),"sample_descriptors":len(samples),
        "firmware_crc32":f"{crc32(archive_firmware):08X}",
        "firmware_sha1":sha1(archive_firmware),
        "wave1_crc32":f"{crc32(wave1):08X}","wave1_sha1":sha1(wave1),
        "bank0_programs":[
            {"program":pc+1,"firmware_voice_index":voice_index,
             "name":voices[voice_index]["name"],
             "element_count":len(voices[voice_index]["elements"])}
            for pc,voice_index in enumerate(bank0)
        ],
        "wave2":{"status":"NO_DUMP","physical_chip":"IC21",
                 "capacity_bytes":WAVE2_SIZE,
                 "reason":"No genuine CS1x IC21 byte image found; intentionally no placeholder file is emitted."},
        "bus_map":"hypothesis: Wave1 at 0x000000; not a traced CS1x IC20 address window",
        "root_pitch":"0x0800 baseline; descriptor root/fine and element note shift applied; hypothesis",
        "control_profile":"same provisional dry profile for each zone; not recovered from Yamaha firmware",
        "dsp_preview":{"preset":dsp_preview,"wet_percent":dsp_preview_mix if dsp_preview != "off" else 0,
                       "implementation":"software post-SWP00 preview; not native MEG" if dsp_preview != "off" else "off"},
        "performance_bank":"128 generated one-layer SysEx slots for Bank MSB 0 / LSB 0 / Program 1-128",
        "warnings":["Not a verified CS1x factory voice map.","Does not include CS1x PRE Performance voices.","Wave ROM data are user-supplied and remain local."]
    }
    (output/"bundle-manifest.json").write_text(json.dumps(manifest,indent=2)+"\n",encoding="utf-8")
    (output/"README.txt").write_text(
        "# MU50 v1.05 XG Bank 0 reference bundle — experimental only\n\n"
        "This local-only bundle exposes 128 MU50 XG Normal Bank 0 programs through the CS1x Performance transport and the SWP00 renderer. "
        "All sample/zone/control/bus evidence remains hypothesis-only; this is not a verified CS1x or complete MU50 clone.\n\n"
        f"- {len(zones)} note/velocity zones across 128 programs\n"
        f"- {len(samples)} referenced Wave ID/sample descriptors\n"
        "- Wave ROM1 is the supplied MU50 pair byte-match reference for XR709A00; it is not a physical CS1x IC20 read.\n"
        "- IC21 / Wave ROM2 is marked NO_DUMP (512 KiB); no fake placeholder image is included or mapped.\n"
        "- The 16 SWP00 control bytes are a provisional development dry profile, shared across voices.\n"
        "- Root pitch uses the existing 0x0800 reference baseline plus MU50 descriptor root/fine and element note shift; still hypothesis.\n"
        + (f"- DSP Preview: {dsp_preview} at {dsp_preview_mix}% wet, post-SWP00 only; not native MEG.\n"
           if dsp_preview != "off" else
           "- DSP Preview is OFF so the initial audition isolates the SWP00/Wave ROM signal.\n")
        + "\nStandalone: File -> Load Experimental Reference Runtime Bundle… and select this directory.\n"
        "AU: copy the directory to ~/Library/Application Support/Yamaha CS1x/RuntimeBundle/ only for intentional experimental audition; restart Logic.\n"
        "Keep separate from any evidence-verified CS1x runtime.\n",encoding="utf-8")
    write_macos_installer(output)
    return manifest

def write_macos_installer(output):
    script = """#!/bin/bash
set -euo pipefail
SOURCE_DIR="$(cd "$(dirname "$0")" && pwd)"
RUNTIME_INI="$SOURCE_DIR/runtime.ini"
DEST="$HOME/Library/Application Support/Yamaha CS1x/RuntimeBundle"
if [[ ! -f "$RUNTIME_INI" ]]; then
  echo "runtime.ini not found beside this installer."
  exit 1
fi
mkdir -p "$(dirname "$DEST")"
if [[ -e "$DEST" ]]; then
  BACKUP="${DEST}.backup.$(date +%Y%m%d-%H%M%S)"
  mv "$DEST" "$BACKUP"
  echo "Existing RuntimeBundle backed up to:"
  echo "$BACKUP"
fi
ditto "$SOURCE_DIR" "$DEST"
echo
echo "MU50 Wave ROM1 reference bundle installed:"
echo "$DEST"
echo
echo "This is an experimental/cross-model reference, not a verified CS1x factory ROM map."
echo "Restart Logic so the Audio Unit reloads the bundle."
read -r -p "Press Return to close this window..." _
"""
    installer = output / "Install-MU50-Wave-ROM1-Reference.command"
    installer.write_text(script, encoding="utf-8")
    installer.chmod(0o755)


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--input-zip",type=pathlib.Path,required=True)
    ap.add_argument("--output",type=pathlib.Path,required=True)
    ap.add_argument("--dsp-preview",choices=("off","room","hall","chorus","hall_chorus"),default="off")
    ap.add_argument("--dsp-preview-mix",type=int,default=28)
    args=ap.parse_args()
    try: result=build(args.input_zip,args.output,dsp_preview=args.dsp_preview,
                      dsp_preview_mix=args.dsp_preview_mix)
    except (OSError,zipfile.BadZipFile,BundleError) as exc: ap.error(str(exc))
    print(json.dumps(result,indent=2))
    return 0
if __name__=="__main__": raise SystemExit(main())
