"""Sample G1 motion channels offline for the warden. See README.md for inputs."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import sys

import numpy as np

HERE = Path(__file__).resolve().parent


def verify(path, expected):
    with path.open("rb") as source:
        digest = hashlib.file_digest(source, "sha256").hexdigest()
    if digest != expected:
        raise ValueError(f"Unexpected input hash for {path}: {digest}")


def knell(graph):
    from generate_brace import MODEL_SHA, g1_pose, normalized, run_cpu

    verify(graph, MODEL_SHA)
    # Guarded stance to deep crouch with raised forearms.
    context = g1_pose(0.77, -0.12, 0.26, -0.08, 0.35)
    target = g1_pose(0.63, -0.62, 1.21, -0.92, 1.06)
    valid = np.ones((1, 8), np.int32)
    outputs = run_cpu(
        graph,
        dict(
            context_qpos=context,
            target_qpos=target,
            has_global_root_values=valid,
            has_local_root_values=valid,
            has_local_poses=valid,
            allowed_pred_num_tokens=np.ones((1, 11), np.int32),
        ),
    )
    tokens = int(outputs["pred_num_tokens"].item())
    poses = outputs["pred_qpos"][0, 3 : tokens * 4 - 3]
    return dict(
        fps=30,
        model_sha256=MODEL_SHA,
        tokens=tokens,
        depth=normalized(poses[:, [10, 16]].mean(axis=1)),
        shoulder=normalized(poses[:, [22, 29]].mean(axis=1)),
    )


def procession(checkpoint, example):
    import torch
    from kimodo import load_model
    from kimodo.constraints import FullBodyConstraintSet
    from kimodo.motion_rep.feature_utils import compute_heading_angle
    from generate_sway import SAMPLE, WEIGHTS, lateral_channel

    verify(checkpoint / "model.safetensors", WEIGHTS)
    verify(example, SAMPLE)

    class PoseOnly(torch.nn.Module):
        def forward(self, prompts):
            if any(prompts):
                raise ValueError("Expected joint-only conditioning")
            return torch.zeros(len(prompts), 1, 4096), [0] * len(prompts)

    os.environ["CHECKPOINT_DIR"] = str(checkpoint.resolve().parent)
    torch.set_num_threads(2)
    torch.manual_seed(53)
    model = load_model("Kimodo-G1-RP-v1", device="cpu", text_encoder=PoseOnly())
    with np.load(example, allow_pickle=False) as source:
        indices = [99, 117, 134]
        xyz = torch.as_tensor(source["posed_joints"][indices])
        rotation = torch.as_tensor(source["global_rot_mats"][indices])
    xyz -= xyz[0, 0] * torch.tensor([1, 0, 1])
    keys = FullBodyConstraintSet(model.skeleton, torch.tensor([0, 26, 44]), xyz, rotation)
    with torch.inference_mode():
        result = model(
            "",
            45,
            num_denoising_steps=18,
            constraint_lst=[keys],
            cfg_type="regular",
            cfg_weight=2.0,
            post_processing=False,
            first_heading_angle=compute_heading_angle(xyz[None, :1], model.skeleton).flatten(),
            return_numpy=False,
        )
    samples = result["posed_joints"].cpu().numpy()
    if samples.shape != (45, 34, 3) or not np.isfinite(samples).all():
        raise ValueError("Invalid G1 gait")
    return dict(fps=30, model_sha256=WEIGHTS, seed=53, lateral=lateral_channel(samples))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mecha", type=Path, help="Pinned Mecha-Hack-XR source checkout")
    sub = parser.add_subparsers(dest="clip", required=True)
    sub.add_parser("knell").add_argument("graph", type=Path)
    walk = sub.add_parser("procession")
    walk.add_argument("checkpoint", type=Path)
    walk.add_argument("example", type=Path)
    args = parser.parse_args()
    sys.path.insert(0, str(args.mecha.resolve() / "art/mecha/motion-evaluation/reference"))
    if args.clip == "knell":
        path, record = HERE / "brace.json", knell(args.graph)
    else:
        path, record = HERE / "kimodo-sway.json", procession(args.checkpoint, args.example)
    path.write_text(json.dumps(record, indent=2) + "\n")
