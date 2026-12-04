// A coller dans ChirpStack : Device profile > Payload codec > Custom JavaScript
function decodeUplink(input) {
  var b = input.bytes;
  var t = (b[0] << 8) | b[1];
  if (t & 0x8000) t -= 0x10000;
  return {
    data: {
      temperature_c: t / 100,
      humidite_pct: ((b[2] << 8) | b[3]) / 100,
      pression_hpa: ((b[4] << 8) | b[5]) / 10
    }
  };
}
