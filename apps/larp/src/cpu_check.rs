//! LinkoArts: the host processor must have the console processor's (Zen 2)
//! instructions the title's code uses and `larp_loader::console_insn` does
//! not do in software. Without AVX2, FMA, BMI1, BMI2 or LZCNT (Intel before
//! the 4th-generation Core, Haswell) the title faults on them or, for LZCNT,
//! which such a processor reads as BSR, computes wrong values, and players'
//! starts stood still right after the hooks with no frame (an Ivy Bridge
//! Xeon E5-2670 v2 and a Sandy Bridge i7-2600, 11 Dec 2026). The start is
//! refused at once with the reason, instead of a window that never comes.
//! `LARP_ALLOW_OLD_CPU=1` starts anyway.

/// The instructions checked, by the names the reason gives.
const NEEDED: [&str; 5] = ["AVX2", "FMA", "BMI1", "BMI2", "LZCNT"];

/// The needed instructions `have` says are missing.
fn missing(have: impl Fn(&str) -> bool) -> Vec<&'static str> {
    NEEDED.iter().copied().filter(|name| !have(name)).collect()
}

#[cfg(target_arch = "x86_64")]
fn host_has(name: &str) -> bool {
    match name {
        "AVX2" => std::arch::is_x86_feature_detected!("avx2"),
        "FMA" => std::arch::is_x86_feature_detected!("fma"),
        "BMI1" => std::arch::is_x86_feature_detected!("bmi1"),
        "BMI2" => std::arch::is_x86_feature_detected!("bmi2"),
        "LZCNT" => std::arch::is_x86_feature_detected!("lzcnt"),
        _ => true,
    }
}

#[cfg(not(target_arch = "x86_64"))]
fn host_has(_: &str) -> bool {
    true
}

/// The reason a start is refused, or none.
fn refusal(missing: &[&str], allowed: bool) -> Option<String> {
    if missing.is_empty() || allowed {
        return None;
    }
    Some(format!(
        "this processor lacks {}, which the game's code uses and larp cannot do in software: the game would hang or \
         stop at the start. It needs an Intel Core of the 4th generation (Haswell, 2013) or newer, or an AMD Ryzen. \
         LARP_ALLOW_OLD_CPU=1 starts anyway.",
        missing.join(", ")
    ))
}

/// Says the processor's missing instructions and refuses the start when there are any.
pub fn check() -> anyhow::Result<()> {
    let gone = missing(host_has);
    let allowed = std::env::var("LARP_ALLOW_OLD_CPU").is_ok_and(|v| v.trim() == "1");
    if !gone.is_empty() {
        println!("cpu            missing instructions of the console's processor: {}", gone.join(", "));
    }
    match refusal(&gone, allowed) {
        Some(reason) => anyhow::bail!(reason),
        None => Ok(()),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn an_old_processor_is_refused_with_what_it_lacks_unless_allowed() {
        let ivy_bridge = missing(|n| !matches!(n, "AVX2" | "FMA" | "BMI1" | "BMI2" | "LZCNT"));
        assert_eq!(ivy_bridge, NEEDED);
        let why = refusal(&ivy_bridge, false).unwrap();
        assert!(why.contains("AVX2, FMA, BMI1, BMI2, LZCNT"), "{why}");
        assert!(why.contains("Haswell"), "{why}");
        assert_eq!(refusal(&ivy_bridge, true), None);
        assert!(missing(|_| true).is_empty());
        assert_eq!(refusal(&[], false), None);
    }

    #[test]
    #[cfg(target_arch = "x86_64")]
    fn the_test_machine_has_them_all() {
        assert!(missing(host_has).is_empty());
    }
}
