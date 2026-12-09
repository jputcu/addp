import os

from conan import ConanFile
from conan.tools.cmake import CMake, CMakeToolchain, cmake_layout
from conan.tools.build import can_run
from conan.tools.files import copy


class AddpConan(ConanFile):
    name = "addp"
    version = "1.1.5"
    settings = "os", "compiler", "build_type", "arch"
    generators = "CMakeDeps"
    exports_sources = "CMakeLists.txt", "src/addp/*", "src/addpc/*", "src/unittest/*"
    requires = "boost/[>=1.80.0 <=1.88.0]"

    options = {"client": [True, False]}
    default_options = {"client": False}

    def generate(self):
        tc = CMakeToolchain(self)
        tc.variables["ADDP_CLIENT_APP"] = self.options.client
        # The recipe version is the only source; CMake compiles it into addp::version()
        tc.variables["VERSION"] = str(self.version)
        tc.generate()

    def build(self):
        cmake = CMake(self)
        cmake.configure()
        cmake.build()
        if can_run(self):
            cmake.test()

    def layout(self):
        cmake_layout(self)
        self.cpp.source.includedirs = [os.path.join("src")]
        self.cpp.build.libdirs = [os.path.join("src" ,"addp")]

    def package(self):
        copy(self, "*.hpp", os.path.join(self.source_folder, "src", "addp"), os.path.join(self.package_folder, "include", "addp"))
        copy(self, "*.a", self.build_folder, os.path.join(self.package_folder, "lib"), keep_path=False)

    def package_info(self):
        self.cpp_info.libs = ["addp"]
        if self.settings.os == "Windows":
            self.cpp_info.system_libs.append("ws2_32")

