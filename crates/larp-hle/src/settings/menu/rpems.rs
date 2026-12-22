//! LinkoArts: EMS deeper (server `ems.rs`, «РП-EMS-глубже-договор-15.12.md», 15 Dec 2026): what the
//! mod writes into `status.ini` from the server's parts `ems` (a medic on duty) and `health` (the
//! one hurt): keys `ems_*` and `inj_*` in `[rp]`, and the sections below, each row as the server
//! gave it. The pages are `look::player`'s (`player_ems.rs`).

/// The sections of these parts.
pub(in crate::settings) const SECTIONS: [&str; 7] =
    ["[rp_ems_call]", "[rp_ems_crew]", "[rp_ems_patient]", "[rp_ems_diag]", "[rp_ems_item]", "[rp_wound]", "[rp_ems_report]"];

/// One row of a section: its keys as written.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct EmsRow(pub(in crate::settings) Vec<(String, String)>);

impl EmsRow {
    pub(in crate::settings) fn get(&self, k: &str) -> &str {
        self.0.iter().find(|(key, _)| key == k).map_or("", |(_, v)| v.as_str())
    }

    pub(in crate::settings) fn num(&self, k: &str) -> Option<i64> {
        self.get(k).parse().ok()
    }

    pub(in crate::settings) fn flag(&self, k: &str) -> bool {
        self.get(k) == "1"
    }
}

#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpEms {
    /// `[rp]`'s `ems_*`, `inj_*` and `aid_*`.
    pub(in crate::settings) keys: EmsRow,
    pub(in crate::settings) calls: Vec<EmsRow>,
    pub(in crate::settings) crew: Vec<EmsRow>,
    pub(in crate::settings) patients: Vec<EmsRow>,
    pub(in crate::settings) diag: Vec<EmsRow>,
    pub(in crate::settings) items: Vec<EmsRow>,
    pub(in crate::settings) wounds: Vec<EmsRow>,
    pub(in crate::settings) reports: Vec<EmsRow>,
    /// The section being read.
    at: usize,
}

impl RpEms {
    pub(in crate::settings) fn key(&self, k: &str) -> &str {
        self.keys.get(k)
    }

    /// A medic on duty: the server sends part `ems`.
    pub(in crate::settings) fn on_duty(&self) -> bool {
        !self.key("ems_status").is_empty()
    }

    /// Hurt, or in a hospital bed: the server sends part `health`.
    pub(in crate::settings) fn hurt(&self) -> bool {
        !self.key("inj_blood").is_empty()
    }

    fn list(&mut self, at: usize) -> &mut Vec<EmsRow> {
        match at {
            0 => &mut self.calls,
            1 => &mut self.crew,
            2 => &mut self.patients,
            3 => &mut self.diag,
            4 => &mut self.items,
            5 => &mut self.wounds,
            _ => &mut self.reports,
        }
    }

    /// A section's header (one of [`SECTIONS`]): a new row of it.
    pub(in crate::settings) fn begin(&mut self, header: &str) {
        self.at = SECTIONS.iter().position(|s| *s == header).unwrap_or(6);
        let at = self.at;
        self.list(at).push(EmsRow::default());
    }

    /// A key of the row being read.
    pub(in crate::settings) fn field(&mut self, k: &str, v: String) {
        let at = self.at;
        if let Some(row) = self.list(at).last_mut() {
            row.0.push((k.to_owned(), v));
        }
    }

    /// A key of `[rp]`: kept when it is this part's.
    pub(in crate::settings) fn rp_key(&mut self, k: &str, v: String) -> bool {
        let mine = ["ems_", "inj_", "aid_"].iter().any(|p| k.starts_with(p));
        if mine {
            self.keys.0.push((k.to_owned(), v));
        }
        mine
    }
}
