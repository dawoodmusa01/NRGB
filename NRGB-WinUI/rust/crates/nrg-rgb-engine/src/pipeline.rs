//! Authoritative Apply lifecycle. Success requires engine-confirmed channels.
use std::collections::BTreeSet;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum OperationState { Requested, Validated, Authorized, Queued, Transmitted, Applied, PartiallyApplied, Failed, TimedOut, Cancelled }

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ApplyRequest {
    pub operation_id: String,
    pub generation: u64,
    pub device_id: String,
    pub channel_ids: Vec<String>,
    pub effect_id: String,
    pub rgb: [u8;3],
    pub brightness: u8,
    pub speed: u8,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ApplyOutcome {
    pub operation_id: String,
    pub state: OperationState,
    pub applied_channels: Vec<String>,
    pub skipped_channels: Vec<String>,
    pub message: String,
}

#[derive(Debug, Default)]
pub struct RgbOperationPipeline { active_generation: Option<u64>, last_completed_generation: u64 }

impl RgbOperationPipeline {
    pub fn begin(&mut self, req:&ApplyRequest) -> Result<OperationState,String> {
        if self.active_generation.is_some() { return Err("another operation is active".into()); }
        if req.operation_id.trim().is_empty() || req.device_id.trim().is_empty() || req.effect_id.trim().is_empty() || req.channel_ids.is_empty() {
            return Err("invalid apply request".into());
        }
        if req.brightness > 100 || req.speed > 100 { return Err("brightness/speed out of range".into()); }
        if req.generation <= self.last_completed_generation { return Err("stale generation".into()); }
        self.active_generation=Some(req.generation);
        Ok(OperationState::Queued)
    }
    pub fn complete(&mut self, req:&ApplyRequest, engine_applied:&[String]) -> ApplyOutcome {
        let requested:BTreeSet<&str>=req.channel_ids.iter().map(|s|s.as_str()).collect();
        let applied:Vec<String>=engine_applied.iter().filter(|c|requested.contains(c.as_str())).cloned().collect();
        let skipped:Vec<String>=req.channel_ids.iter().filter(|c|!applied.contains(c)).cloned().collect();
        let state=if skipped.is_empty() && !applied.is_empty() {OperationState::Applied}
            else if applied.is_empty() {OperationState::Failed} else {OperationState::PartiallyApplied};
        self.finish(req.generation);
        ApplyOutcome{operation_id:req.operation_id.clone(),state,applied_channels:applied,skipped_channels:skipped,
            message:match state{OperationState::Applied=>"Engine confirmed all channels.".into(),OperationState::PartiallyApplied=>"Engine confirmed only some channels.".into(),_=>"Engine confirmed no channels.".into()}}
    }
    pub fn fail(&mut self, req:&ApplyRequest, state:OperationState, message:&str)->ApplyOutcome{
        self.finish(req.generation);
        ApplyOutcome{operation_id:req.operation_id.clone(),state,applied_channels:vec![],skipped_channels:req.channel_ids.clone(),message:message.into()}
    }
    fn finish(&mut self,generation:u64){ self.active_generation=None; self.last_completed_generation=self.last_completed_generation.max(generation); }
}

#[cfg(test)]
mod tests {
    use super::*;
    fn req(gen:u64)->ApplyRequest{ApplyRequest{operation_id:format!("op{gen}"),generation:gen,device_id:"asus".into(),channel_ids:vec!["h1".into(),"h2".into()],effect_id:"static".into(),rgb:[255,0,0],brightness:100,speed:50}}
    #[test] fn success_only_confirmed(){let mut p=RgbOperationPipeline::default();let r=req(1);p.begin(&r).unwrap();assert_eq!(p.complete(&r,&["h1".into(),"h2".into()]).state,OperationState::Applied);}
    #[test] fn partial_and_empty_not_success(){let mut p=RgbOperationPipeline::default();let r=req(1);p.begin(&r).unwrap();assert_eq!(p.complete(&r,&["h1".into()]).state,OperationState::PartiallyApplied);let r=req(2);p.begin(&r).unwrap();assert_eq!(p.complete(&r,&[]).state,OperationState::Failed);}
    #[test] fn sequential_after_timeout_and_stale_rejected(){let mut p=RgbOperationPipeline::default();let r=req(1);p.begin(&r).unwrap();p.fail(&r,OperationState::TimedOut,"timeout");assert!(p.begin(&req(1)).is_err());assert!(p.begin(&req(2)).is_ok());}
}
