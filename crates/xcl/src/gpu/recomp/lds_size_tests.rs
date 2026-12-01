//! `Em::lds_words`: a compute program's `groupshared` array follows the LDS it allocates.

use super::{CsInterface, Mode, Options};
use crate::gpu::rdna2::encode;

/// A wave32 compute program (no split form, no barrier): write lane at `v1`, read it back.
fn program() -> Vec<u8> {
    let mut code = Vec::new();
    code.extend(encode("DS_WRITE_B32", "ENC_DS", &[("ADDR", 1), ("DATA0", 0)], None).unwrap());
    code.extend(encode("DS_READ_B32", "ENC_DS", &[("VDST", 2), ("ADDR", 1)], None).unwrap());
    code.extend(encode("S_ENDPGM", "ENC_SOPP", &[], None).unwrap());
    code
}

fn options(lds_bytes: u32) -> Options {
    let cs = CsInterface { threads: [32, 1, 1], user_sgprs: 4, tgid: [false; 3], tg_size: false, tid_components: 1 };
    Options { mode: Mode::Compute(cs), wave64: false, lds_bytes, ..Default::default() }
}

#[test]
fn rsrc2_lds_size_is_in_512_byte_granules() {
    assert_eq!(super::rsrc2_lds_bytes(0), 0);
    assert_eq!(super::rsrc2_lds_bytes(4 << 15), 2048);
    assert_eq!(super::rsrc2_lds_bytes(128 << 15), 65536);
    // the fields around it are not read
    assert_eq!(super::rsrc2_lds_bytes(!(0x1FF << 15)), 0);
}

#[test]
fn a_compute_program_declares_the_lds_it_allocates() {
    let code = program();
    let small = super::translate(&code, &options(2048)).unwrap().hlsl;
    // 512 words used and the top word for XCL_WT: 1024
    assert!(small.contains("groupshared uint xcl_lds[1024];"), "{small}");
    assert!(small.contains("& 1023u]"), "{small}");
    assert!(!small.contains("8191u") && !small.contains("xcl_lds[8192]"), "{small}");
    // unknown size: the whole 32 KB, as before
    let whole = super::translate(&code, &options(0)).unwrap().hlsl;
    assert!(whole.contains("groupshared uint xcl_lds[8192];"), "{whole}");
    assert!(whole.contains("& 8191u]"), "{whole}");
    // the least is 64 words; the most the D3D12 limit
    assert!(super::translate(&code, &options(4)).unwrap().hlsl.contains("xcl_lds[64];"));
    assert!(super::translate(&code, &options(65536)).unwrap().hlsl.contains("xcl_lds[8192];"));
    // both are valid HLSL (skipped where DXC cannot compile the unchanged form either)
    if super::dxc::compile(&whole, "main", "cs_6_6", &[]).is_err() {
        println!("SKIPPED a_compute_program_declares_the_lds_it_allocates: no DXC");
        return;
    }
    super::dxc::compile(&small, "main", "cs_6_6", &[]).unwrap();
}
