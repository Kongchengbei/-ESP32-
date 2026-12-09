# Third-party notices

`src/HUSKYLENS/` contains source from DFRobot's official [HUSKYLENSArduino repository](https://github.com/HuskyLens/HUSKYLENSArduino), pinned to commit `6051643d783190bf5118e61f42554db4b79568a2` (`library.properties` version 1.0.1). The upstream header identifies DFRobot copyright and the GNU Lesser General Public License. The upstream source headers are retained. See the [GNU LGPL](https://www.gnu.org/licenses/lgpl-3.0.html) for license terms; confirm the version applicable to the upstream distribution before redistributing modified binaries.

Local compile/correctness compatibility edits in the vendored files:

- `HUSKYLENS.h`: return the result of `writeFirmwareVersion()` from `checkFirmwareVersion()` and remove two unused variable arrays.
- `HuskyLensProtocolCore.c`: return the declared byte pointer from `husky_lens_protocol_write_begin()` and assign endian byte-swap results. The latter does not change ESP32's little-endian behavior.

These edits are applied on top of the pinned source commit and are visible in this project copy.
