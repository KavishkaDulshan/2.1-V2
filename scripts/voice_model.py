# PlatformIO extra script. Adds the target "upload_voice_model", which writes two things that the normal upload does not:
# the ESP-SR model chosen in sdkconfig to the 'voice' partition, and the robot's own voice to the 'speech' partition.
import csv
import os

Import("env")  # noqa: F821

project = env.subst("$PROJECT_DIR")
build = env.subst("$BUILD_DIR")


def partition(name):
    with open(os.path.join(project, "partitions.csv")) as f:
        for row in csv.reader(line for line in f if not line.startswith("#")):
            if row and row[0].strip() == name:
                return row[3].strip(), int(row[4].strip(), 0)
    raise SystemExit(f"partitions.csv has no '{name}' partition")


def upload(target, source, env):
    library = os.path.join(project, "managed_components", "espressif__esp-sr")
    if not os.path.isdir(library):
        raise SystemExit("Build the firmware first, so that ESP-SR is downloaded: pio run")
    sdkconfig = os.path.join(project, "sdkconfig." + env.subst("$PIOENV"))
    pack = os.path.join(library, "model", "movemodel.py")
    if env.Execute(f'"$PYTHONEXE" "{pack}" -d1 "{sdkconfig}" -d2 "{library}" -d3 "{build}"'):
        return 1
    image = os.path.join(build, "srmodels", "srmodels.bin")
    files = ""
    for name, path in (("voice", image), ("speech", os.path.join(project, "speech_data", "speech.dat"))):
        offset, size = partition(name)
        if os.path.getsize(path) > size:
            raise SystemExit(f"{path} does not fit in the '{name}' partition")
        files += f' {offset} "{path}"'
    env.AutodetectUploadPort()
    esptool = os.path.join(env.PioPlatform().get_package_dir("tool-esptoolpy"), "esptool.py")
    return env.Execute(f'"$PYTHONEXE" "{esptool}" --chip esp32s3 --port "$UPLOAD_PORT" --baud 921600 write_flash{files}')


env.AddCustomTarget("upload_voice_model", None, upload, title="Upload Voice Model",
                    description="Write the keyword model and the robot's own voice")
