//! Which of a repository's releases is the newest, by its version, not by where GitHub lists it.
//!
//! GitHub's list of releases is not in the order of the versions: on 14 Dec 2026 the online mod's
//! listed `v1.1.1-linkoarts.9` before `.12`, `.11`, `.10`, and a launcher that took the first one
//! "updated" every player's online mod back to `.9` at each Play (a server wanting release 10 or
//! newer then turns them away). So the newest is the highest version: the numbers in the tag
//! compared one by one (`v1.1.1-linkoarts.12` is 1, 1, 1, 12), the later `created_at` between two
//! of the same; a tag without a number is placed by its `created_at` alone.

use std::cmp::Ordering;

/// The numbers of a tag, in order (`v0.48.16` is 0, 48, 16); none when it has none.
pub(crate) fn numbers(tag: &str) -> Option<Vec<u64>> {
    let found: Vec<u64> = tag
        .split(|c: char| !c.is_ascii_digit())
        .filter(|part| !part.is_empty())
        .map(|part| part.parse().ok())
        .collect::<Option<_>>()?;
    (!found.is_empty()).then_some(found)
}

/// Two versions' numbers compared one by one, a missing one as 0 (`0.48` is `0.48.0`).
fn by_numbers(a: &[u64], b: &[u64]) -> Ordering {
    let n = a.len().max(b.len());
    (0..n)
        .map(|i| a.get(i).unwrap_or(&0).cmp(b.get(i).unwrap_or(&0)))
        .find(|o| o.is_ne())
        .unwrap_or(Ordering::Equal)
}

/// `items` newest first: by version (the numbers in the tag, one by one), the later `created`
/// first between two of the same version; tags without a number after every versioned one, the
/// later first. The order a list of versions is shown in.
pub(crate) fn sort_newest_first<T>(
    items: &mut [T],
    tag: impl Fn(&T) -> &str,
    created: impl Fn(&T) -> &str,
) {
    items.sort_by(|a, b| match (numbers(tag(a)), numbers(tag(b))) {
        (Some(x), Some(y)) => by_numbers(&y, &x).then_with(|| created(b).cmp(created(a))),
        (Some(_), None) => Ordering::Less,
        (None, Some(_)) => Ordering::Greater,
        (None, None) => created(b).cmp(created(a)),
    });
}

/// Whether `tag` is no newer than `ceiling`: its numbers no higher, one by one; a tag without a
/// number (or a ceiling without one) only when it is the ceiling itself.
pub(crate) fn not_newer(tag: &str, ceiling: &str) -> bool {
    if tag == ceiling {
        return true;
    }
    match (numbers(tag), numbers(ceiling)) {
        (Some(t), Some(c)) => by_numbers(&t, &c) != Ordering::Greater,
        _ => false,
    }
}

/// The newest of `items` by their tags (`tag`) and creation times (`created`, ISO 8601, which
/// compare as text): the highest version, the later of two with the same; one whose tag has no
/// number counts by its creation time, and wins over the highest version if it was made later.
pub(crate) fn newest<T>(
    items: Vec<T>,
    tag: impl Fn(&T) -> &str,
    created: impl Fn(&T) -> &str,
) -> Option<T> {
    let (versioned, plain): (Vec<T>, Vec<T>) = items
        .into_iter()
        .partition(|item| numbers(tag(item)).is_some());
    let best = versioned.into_iter().max_by(|a, b| {
        let (na, nb) = (numbers(tag(a)).unwrap(), numbers(tag(b)).unwrap());
        by_numbers(&na, &nb).then_with(|| created(a).cmp(created(b)))
    });
    let latest_plain = plain.into_iter().max_by(|a, b| created(a).cmp(created(b)));
    match (best, latest_plain) {
        (Some(v), Some(p)) => Some(if created(&p) > created(&v) { p } else { v }),
        (v, p) => v.or(p),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn pick<'a>(list: &[(&'a str, &'a str)]) -> Option<&'a str> {
        newest(list.to_vec(), |r| r.0, |r| r.1).map(|r| r.0)
    }

    #[test]
    fn the_online_mods_newest_is_12_not_the_9_github_lists_first() {
        // GitHub's own order of 14 Dec 2026.
        let list = [
            ("v1.1.1-linkoarts.9", "2026-12-14T07:45:06Z"),
            ("v1.1.1-linkoarts.12", "2026-12-14T11:59:44Z"),
            ("v1.1.1-linkoarts.11", "2026-12-14T11:28:53Z"),
            ("v1.1.1-linkoarts.10", "2026-12-14T10:02:47Z"),
            ("v1.1.1-linkoarts.8", "2026-12-13T20:28:17Z"),
        ];
        assert_eq!(pick(&list), Some("v1.1.1-linkoarts.12"));
        // Whatever the order.
        let mut reversed = list;
        reversed.reverse();
        assert_eq!(pick(&reversed), Some("v1.1.1-linkoarts.12"));
    }

    #[test]
    fn a_list_of_versions_is_newest_first_by_number_not_by_date() {
        // As L/A Port lists them after the old releases were copied over (21 Dec 2026): the
        // copies were published last, so GitHub's date order is not the versions'.
        let mut list = vec![
            ("v0.49.10", "2026-12-21T10:00:00Z"),
            ("v0.10", "2026-12-21T12:00:00Z"),
            ("v0.49.8", "2026-12-21T09:00:00Z"),
            ("v0.48.36", "2026-12-21T11:00:00Z"),
            ("v0.49.9", "2026-12-21T11:30:00Z"),
        ];
        sort_newest_first(&mut list, |r| r.0, |r| r.1);
        let tags: Vec<&str> = list.iter().map(|r| r.0).collect();
        assert_eq!(
            tags,
            ["v0.49.10", "v0.49.9", "v0.49.8", "v0.48.36", "v0.10"]
        );
    }

    #[test]
    fn a_ceiling_lets_in_its_own_version_and_older_ones() {
        assert!(not_newer("v0.11.1-alpha", "v0.11.1-alpha"));
        assert!(not_newer("v0.11.0-alpha", "v0.11.1-alpha"));
        assert!(not_newer("v0.10.2-alpha", "v0.11.1-alpha"));
        assert!(!not_newer("v0.12.0-alpha", "v0.11.1-alpha"));
        assert!(!not_newer("v0.14.1-alpha", "v0.11.1-alpha"));
        assert!(not_newer("alpha-2.2", "alpha-2.3"));
        assert!(!not_newer("v0.41.2", "v0.41.1"));
        // A release candidate of a version below the ceiling.
        assert!(not_newer("v0.39.0-rc.5", "v0.41.1"));
        // Without numbers: only the ceiling itself.
        assert!(not_newer("latest", "latest"));
        assert!(!not_newer("nightly", "v1.0"));
        assert!(!not_newer("v1.0", "nightly"));
    }

    #[test]
    fn versions_by_number_then_by_date() {
        // The build's: 0.48.16 over 0.48.9, 0.48 as 0.48.0.
        assert_eq!(
            pick(&[("v0.48.9", "b"), ("v0.48.16", "a"), ("v0.48", "c")]),
            Some("v0.48.16")
        );
        assert_eq!(pick(&[("v0.48", "2"), ("v0.48.0", "1")]), Some("v0.48"));
        // The same version twice: the later one.
        assert_eq!(
            pick(&[("v1.0", "2026-01-01"), ("v1.0", "2026-02-01")].map(|r| r)),
            Some("v1.0")
        );
        let same = [("v1.0-a", "2026-01-01"), ("v1.0-b", "2026-02-01")];
        assert_eq!(pick(&same), Some("v1.0-b"));
        // Mods' other tags.
        assert_eq!(pick(&[("v0.5.2", "1"), ("v0.5.10", "0")]), Some("v0.5.10"));
        assert_eq!(
            pick(&[("alpha-2.0", "1"), ("alpha-10.0", "0")]),
            Some("alpha-10.0")
        );
    }

    #[test]
    fn a_tag_without_a_number_counts_by_its_date() {
        assert_eq!(
            pick(&[("v1.2", "2026-01-01"), ("latest", "2026-03-01")]),
            Some("latest")
        );
        assert_eq!(
            pick(&[("v1.2", "2026-03-01"), ("latest", "2026-01-01")]),
            Some("v1.2")
        );
        assert_eq!(
            pick(&[("nightly", "2026-01-01"), ("latest", "2026-03-01")]),
            Some("latest")
        );
        assert_eq!(pick(&[]), None);
        assert_eq!(numbers("v1.1.1-linkoarts.12"), Some(vec![1, 1, 1, 12]));
        assert_eq!(numbers("latest"), None);
    }
}
