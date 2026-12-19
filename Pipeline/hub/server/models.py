"""Pydantic data models for Pipeline Hub API responses and requests.
Exports: FileEntry, StageInfo, SlotCard, AssetSummary, AssetDetail, JobRecord,
         CreateAssetRequest, RunJobRequest, PathActionRequest.
"""
from __future__ import annotations

from typing import Any, Literal
from pydantic import BaseModel, Field

StageState = Literal["pass", "stale", "fail", "todo", "na"]
AssetKind = Literal["outfit", "groom", "animation"]
StageDomain = Literal["concept", "blender", "ue5", "qa", "mocap"]


class FileEntry(BaseModel):
    name: str
    rel_path: str
    short_dir: str = ""
    group: str
    ext: str
    size_bytes: int
    mtime: float
    is_image: bool = False
    is_blend: bool = False
    slot_hint: str = ""
    sheet_tier: str = ""
    sheet_group: str = ""


class StageInfo(BaseModel):
    id: str
    label: str
    domain: StageDomain = "blender"
    state: StageState
    detail: str = ""
    reason: str = ""
    action_id: str = ""
    action_label: str = ""
    action_params: dict[str, Any] = Field(default_factory=dict)
    mtime: float | None = None


class SlotCard(BaseModel):
    slot: str
    label: str
    concept_rel: str = ""
    source_count: int = 0
    export_count: int = 0
    texture_count: int = 0
    ue_count: int = 0
    total_count: int = 0


class AssetSummary(BaseModel):
    id: str
    name: str
    kind: AssetKind
    category: str
    description: str
    overall_state: StageState
    progress_pct: int
    thumbnail_rel: str = ""
    tags: list[str] = Field(default_factory=list)
    genders: dict[str, bool] = Field(default_factory=dict)
    counts: dict[str, int] = Field(default_factory=dict)
    stages: list[StageInfo] = Field(default_factory=list)
    next_action_hint: str = ""
    last_modified: float = 0.0


class AssetDetail(AssetSummary):
    raw_dir_rel: str
    ue_content_dir_rel: str
    ue_option_name: str = ""
    slots: list[str] = Field(default_factory=list)
    slot_cards: list[SlotCard] = Field(default_factory=list)
    manifest: dict[str, Any] = Field(default_factory=dict)
    files: dict[str, list[FileEntry]] = Field(default_factory=dict)
    qa_summary: dict[str, Any] | None = None
    cloth_qa_summary: dict[str, Any] | None = None


class JobRecord(BaseModel):
    id: str
    action_id: str
    asset_id: str
    label: str
    status: Literal["queued", "running", "succeeded", "failed"]
    started_at: float
    finished_at: float | None = None
    exit_code: int | None = None
    result: dict[str, Any] | None = None
    logs: list[str] = Field(default_factory=list)


class CreateAssetRequest(BaseModel):
    name: str = Field(min_length=2, max_length=64)
    kind: AssetKind = "outfit"
    category: str = "Armor / Robe"
    description: str = ""
    male_enabled: bool = True
    female_enabled: bool = True


class RunJobRequest(BaseModel):
    asset_id: str
    action_id: str
    params: dict[str, Any] = Field(default_factory=dict)


class PathActionRequest(BaseModel):
    rel_path: str
