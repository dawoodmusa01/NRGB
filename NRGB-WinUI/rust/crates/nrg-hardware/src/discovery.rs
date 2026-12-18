//! Dynamic discovery reconciliation. Detection never authorizes writes.
use std::collections::{BTreeMap, BTreeSet};

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum DiscoveryCapability { Detected, Supported, Experimental, Verified, Blocked, PendingCapture }

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct DiscoveredChannel { pub id: String, pub name: String, pub present: bool, pub controllable: bool }

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct DiscoveredDevice {
    pub id: String,
    pub manufacturer: String,
    pub model: String,
    pub category: String,
    pub present: bool,
    pub capability: DiscoveryCapability,
    pub evidence_source: String,
    pub channels: Vec<DiscoveredChannel>,
}

#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct DiscoverySnapshot { pub devices: Vec<DiscoveredDevice> }

impl DiscoverySnapshot {
    /// Keep only actually present devices/channels, dedupe by stable ID,
    /// and never invent rows. Later provider data wins for the same ID.
    pub fn reconcile(provider_results: Vec<Vec<DiscoveredDevice>>) -> Self {
        let mut by_id: BTreeMap<String, DiscoveredDevice> = BTreeMap::new();
        for devices in provider_results {
            for mut device in devices {
                if !device.present || device.id.trim().is_empty() { continue; }
                let mut seen = BTreeSet::new();
                device.channels.retain(|c| c.present && !c.id.trim().is_empty() && seen.insert(c.id.clone()));
                by_id.insert(device.id.clone(), device);
            }
        }
        Self { devices: by_id.into_values().collect() }
    }
    pub fn removed_ids(&self, current: &Self) -> Vec<String> {
        let now: BTreeSet<&str> = current.devices.iter().map(|d| d.id.as_str()).collect();
        self.devices.iter().filter(|d| !now.contains(d.id.as_str())).map(|d| d.id.clone()).collect()
    }
    /// Working headers only: present + controllable channels of verified devices.
    pub fn working_channel_ids(&self) -> Vec<String> {
        self.devices.iter()
            .filter(|d| d.capability == DiscoveryCapability::Verified)
            .flat_map(|d| d.channels.iter().filter(|c| c.controllable).map(|c| c.id.clone()))
            .collect()
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    fn dev(id:&str, cap:DiscoveryCapability, channels:Vec<DiscoveredChannel>) -> DiscoveredDevice {
        DiscoveredDevice{id:id.into(),manufacturer:"ASUS".into(),model:"TUF".into(),category:"motherboard".into(),present:true,capability:cap,evidence_source:"engine".into(),channels}
    }
    fn ch(id:&str, controllable:bool)->DiscoveredChannel{DiscoveredChannel{id:id.into(),name:id.into(),present:true,controllable}}
    #[test] fn dynamic_two_headers_only() {
        let s=DiscoverySnapshot::reconcile(vec![vec![dev("mb",DiscoveryCapability::Verified,vec![ch("h1",true),ch("h2",true),ch("h3",false)])]]);
        assert_eq!(s.working_channel_ids(),vec!["h1","h2"]);
    }
    #[test] fn empty_and_disconnect() {
        let a=DiscoverySnapshot::reconcile(vec![vec![dev("ram",DiscoveryCapability::Blocked,vec![])]]);
        let b=DiscoverySnapshot::reconcile(vec![vec![]]);
        assert_eq!(a.removed_ids(&b),vec!["ram"]);
        assert!(b.devices.is_empty());
    }
    #[test] fn duplicates_collapse() {
        let s=DiscoverySnapshot::reconcile(vec![vec![dev("x",DiscoveryCapability::Detected,vec![])],vec![dev("x",DiscoveryCapability::Experimental,vec![])]]);
        assert_eq!(s.devices.len(),1);
    }
}
