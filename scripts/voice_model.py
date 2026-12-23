# PlatformIO extra script. Adds the target "upload_voice_model", which packs the ESP-SR model chosen in sdkconfig
# and writes it to the 'voice' partition. The normal upload does not touch that partition.
import csv
import os

Import("env")  # noqa: F821

project = env.subst("$PROJECT_DIR")
build = env.subst("$BUILD_DIR")


def voice_partition():
    with open(os.path.join(project, "partitions.csv")) as f:
        for row in csv.reader(line for line in f if not line.startswith("#")):
            if row and row[0].strip() == "voice":
                return row[3].strip(), int(row[4].strip(), 0)
    raise SystemExit("partitions.csv has no 'voice' partition")


def upload(target, source, env):
    library = os.path.join(project, "managed_components", "espressif__esp-sr")
    if not os.path.isdir(library):
        raise SystemExit("Build the firmware first, so that ESP-SR is downloaded: pio run")
    sdkconfig = os.path.join(project, "sdkconfig." + env.subst("$PIOENV"))
    pack = os.path.join(library, "model", "movemodel.py")
    if env.Execute(f'"$PYTHONEXE" "{pack}" -d1 "{sdkconfig}" -d2 "{library}" -d3 "{build}"'):
        return 1
    image = os.path.join(build, "srmodels", "srmodels.bin")
    offset, size = voice_partition()
    if os.path.getsize(image) > size:
        raise SystemExit("The voice model does not fit in the 'voice' partition")
    env.AutodetectUploadPort()
    esptool = os.path.join(env.PioPlatform().get_package_dir("tool-esptoolpy"), "esptool.py")
    return env.Execute(f'"$PYTHONEXE" "{esptool}" --chip esp32s3 --port "$UPLOAD_PORT" --baud 921600 write_flash {offset} "{image}"')


env.AddCustomTarget("upload_voice_model", None, upload, title="Upload Voice Model",
                    description="Write the keyword model to the 'voice' partition")
