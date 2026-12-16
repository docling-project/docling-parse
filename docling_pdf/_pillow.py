"""Pillow is optional (the extra `pil`); the few calls that need it check for it here."""


def require(feature: str) -> None:
    """Raise a clear error when Pillow, which `feature` needs, is not installed."""
    try:
        import PIL
    except ImportError as error:
        raise ModuleNotFoundError(
            f'{feature} needs Pillow. Install it with: pip install "docling-pdf[pil]"',
            name="PIL",
        ) from error
