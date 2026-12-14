from setuptools import setup, Distribution
from setuptools.command.build_py import build_py as _build_py
import subprocess
import sys
import sysconfig

class CustomBuildPy(_build_py):
    def run(self):
        subprocess.check_call([sys.executable, "local_build.py"])
        super().run()

class BinaryDistribution(Distribution):
    def has_ext_modules(self):
        return True

# Q160: CPython 3.12 and newer get the stable-ABI module (CMakeLists.txt), so one cp312-abi3 wheel;
# 3.11 and free-threaded builds keep a per-version wheel.
abi3 = sys.version_info >= (3, 12) and not sysconfig.get_config_var("Py_GIL_DISABLED")

setup(
    distclass=BinaryDistribution,
    cmdclass={"build_py": CustomBuildPy},
    options={"bdist_wheel": {"py_limited_api": "cp312"}} if abi3 else {},
    zip_safe=False,
)