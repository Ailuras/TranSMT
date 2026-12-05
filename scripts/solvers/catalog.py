"""Solver identities, TranSMT profiles, and experiment definitions."""

from __future__ import annotations

from dataclasses import dataclass


@dataclass(frozen=True)
class TranSMTProfile:
    parikh: bool = True
    factor: bool = True
    witness: bool = True
    path: bool = True
    local: bool = True


TRANSMT_PROFILES = {
    "full": TranSMTProfile(),
    "no-pcp": TranSMTProfile(parikh=False, factor=False),
    "no-parikh": TranSMTProfile(parikh=False),
    "no-factor": TranSMTProfile(factor=False),
    "no-witness": TranSMTProfile(witness=False),
    "no-path": TranSMTProfile(path=False),
    "no-local": TranSMTProfile(local=False),
}
TRANSMT_PROFILE_IDS = tuple(TRANSMT_PROFILES)
TRANSMT_CONFIGURATION_TO_PROFILE = {
    "transmt": "full",
    **{
        f"transmt-{profile}": profile
        for profile in TRANSMT_PROFILE_IDS
        if profile != "full"
    },
}

SOLVER_IDS = ("z3", "cvc5", "ostrich", "z3-noodler", "transmt")
LEGACY_SOLVER_ALIASES = {
    "z3-noodler-transmt": "transmt",
}
CONFIGURATION_TO_SOLVER = {
    "z3": "z3",
    "cvc5": "cvc5",
    "ostrich": "ostrich",
    "z3-noodler": "z3-noodler",
    **{
        configuration: "transmt"
        for configuration in TRANSMT_CONFIGURATION_TO_PROFILE
    },
}
CONFIGURATION_TO_PROFILE = {
    "z3": "default",
    "cvc5": "default",
    "ostrich": "default",
    "z3-noodler": "upstream",
    **TRANSMT_CONFIGURATION_TO_PROFILE,
}
LEGACY_CONFIGURATION_ALIASES = {
    "E": "z3-noodler",
    "F": "transmt",
    "F-PCP": "transmt-no-pcp",
    "F-Parikh": "transmt-no-parikh",
    "F-Factor": "transmt-no-factor",
    "F-Witness": "transmt-no-witness",
    "F-Path": "transmt-no-path",
    "F-Local": "transmt-no-local",
}


def canonical_solver_id(solver: str) -> str:
    """Return the canonical solver ID, accepting documented legacy aliases."""
    canonical = LEGACY_SOLVER_ALIASES.get(solver, solver)
    if canonical not in SOLVER_IDS:
        raise ValueError(f"unknown solver ID: {solver!r}")
    return canonical


def canonical_configuration_id(configuration: str) -> str:
    """Return a descriptive configuration ID, accepting old paper labels."""
    canonical = LEGACY_CONFIGURATION_ALIASES.get(configuration, configuration)
    if canonical not in CONFIGURATION_TO_SOLVER:
        raise ValueError(f"unknown configuration ID: {configuration!r}")
    return canonical


def validate_solver_configuration(solver: str, configuration: str) -> str:
    """Validate one solver/configuration pair and return its canonical solver ID."""
    canonical = canonical_solver_id(solver)
    canonical_configuration = canonical_configuration_id(configuration)
    expected = CONFIGURATION_TO_SOLVER[canonical_configuration]
    if canonical != expected:
        raise ValueError(
            f"configuration {canonical_configuration!r} requires solver {expected!r}, "
            f"not {solver!r}"
        )
    return canonical


@dataclass(frozen=True)
class Arm:
    configuration: str
    solver: str
    profile: str = ""
    statistics: bool = False
    trace: bool = False


@dataclass(frozen=True)
class Experiment:
    name: str
    arms: tuple[Arm, ...]
    expected_formulas: int = 2854
    description: str = ""


END_TO_END = Experiment(
    name="end-to-end",
    description="Five-solver comparison; retained for explicit runs, not scheduled by the default suite.",
    arms=(
        Arm("z3", "z3"),
        Arm("cvc5", "cvc5"),
        Arm("ostrich", "ostrich"),
        Arm("z3-noodler", "z3-noodler"),
        Arm("transmt", "transmt", "full", statistics=True),
    ),
)

ABLATION_EXPERIMENTS = (
    Experiment(
        "ablation-no-pcp",
        (Arm("transmt-no-pcp", "transmt", "no-pcp", statistics=True),),
        description="Disable both Parikh and factor-flow PCP refutation.",
    ),
    Experiment(
        "ablation-no-parikh",
        (Arm("transmt-no-parikh", "transmt", "no-parikh", statistics=True),),
        description="Disable Parikh refutation while retaining factor flow.",
    ),
    Experiment(
        "ablation-no-factor",
        (Arm("transmt-no-factor", "transmt", "no-factor", statistics=True),),
        description="Disable factor-flow while retaining Parikh refutation.",
    ),
    Experiment(
        "ablation-no-witness",
        (Arm("transmt-no-witness", "transmt", "no-witness", statistics=True),),
        description="Disable bounded witness candidates.",
    ),
    Experiment(
        "ablation-no-path",
        (Arm("transmt-no-path", "transmt", "no-path", statistics=True),),
        description="Disable transducer-path equalities.",
    ),
    Experiment(
        "ablation-no-local",
        (Arm("transmt-no-local", "transmt", "no-local", statistics=True),),
        description="Disable local length and content lemmas.",
    ),
)

TRANSMT_ONLY = Experiment(
    name="full-transmt",
    description="TranSMT full profile alone; used to re-run the host arm at a chosen job count.",
    arms=(Arm("transmt", "transmt", "full", statistics=True),),
)

EXPERIMENTS = {
    experiment.name: experiment
    for experiment in (END_TO_END, TRANSMT_ONLY, *ABLATION_EXPERIMENTS)
}

DEFAULT_ABLATIONS = tuple(experiment.name for experiment in ABLATION_EXPERIMENTS)
