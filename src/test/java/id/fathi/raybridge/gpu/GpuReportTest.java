package id.fathi.raybridge.gpu;

import org.junit.jupiter.api.Test;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertTrue;

class GpuReportTest {

    @Test
    void parsesNativeReport() {
        GpuReport r = GpuReport.parse("gpu=NVIDIA GeForce RTX 5050 Laptop GPU\nvramMb=8151\ndlss=1\nrayQuery=0\ndlssReason=\n");
        assertEquals("NVIDIA GeForce RTX 5050 Laptop GPU", r.get("gpu"));
        assertEquals(8151, r.vramMegabytes());
        assertTrue(r.dlssAvailable());
        assertFalse(r.rayQueryAvailable());
        assertEquals("", r.get("tidak ada"));
    }

    @Test
    void missingReportMeansNothingIsAvailable() {
        GpuReport r = GpuReport.parse(null);
        assertFalse(r.dlssAvailable());
        assertEquals(0, r.vramMegabytes());
    }
}
