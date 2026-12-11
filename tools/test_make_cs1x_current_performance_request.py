import unittest

from tools.make_cs1x_current_performance_request import build_current_performance_request


class Cs1xCurrentPerformanceRequestTests(unittest.TestCase):
    def test_default_device_number_zero_request_is_exact(self):
        self.assertEqual(
            build_current_performance_request(),
            bytes.fromhex("F0 43 20 4B 60 00 00 F7"),
        )

    def test_device_number_is_encoded_in_low_nibble_of_2n_status(self):
        for device_number in range(16):
            with self.subTest(device_number=device_number):
                request = build_current_performance_request(device_number)
                self.assertEqual(request[2], 0x20 | device_number)
                self.assertEqual(request[:2], b"\xF0\x43")
                self.assertEqual(request[3:], bytes.fromhex("4B 60 00 00 F7"))

    def test_request_has_no_bulk_response_checksum_or_data_payload(self):
        request = build_current_performance_request(3)
        self.assertEqual(len(request), 8)
        self.assertEqual(request, bytes.fromhex("F0 43 23 4B 60 00 00 F7"))

    def test_rejects_invalid_device_number(self):
        for value in (-1, 16, 128, "1", None):
            with self.subTest(value=value):
                with self.assertRaises(ValueError):
                    build_current_performance_request(value)


if __name__ == "__main__":
    unittest.main()
