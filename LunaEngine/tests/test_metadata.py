import unittest

from lunaengine import MAX_SOURCE_BYTES
from lunaengine.metadata import MetadataError, parse_metadata, version_status


MINIMAL = b'__id__ = "Te-st_09"\n__name__ = "Example"\n'


class MetadataTests(unittest.TestCase):
    def test_required_fields_and_version_default(self):
        self.assertEqual(parse_metadata(MINIMAL), {
            "__id__": "Te-st_09", "__name__": "Example", "__version__": "1.0",
        })

    def test_bom_unicode_and_other_scopes(self):
        source = '\ufeff__id__ = "example"\n__name__ = "Луна 🌙"\n'
        source += 'class Other:\n    __name__ = "Hidden"\n'
        self.assertEqual(parse_metadata(source.encode())["__name__"], "Луна 🌙")

    def test_missing_keys_and_invalid_ids(self):
        for source in (b"", b'__id__="ab"', b'__name__="OK"'):
            with self.subTest(source=source), self.assertRaises(MetadataError):
                parse_metadata(source)
        for value in ("", "x", "1x", "a/b", "A" * 33, "Lúna"):
            with self.subTest(value=value), self.assertRaises(MetadataError):
                parse_metadata(f'__id__={value!r}\n__name__="Hi"'.encode())
        self.assertEqual(parse_metadata(MINIMAL.replace(b"Te-st_09", b"a"*32))["__id__"], "a"*32)

    def test_invalid_source_and_literal_types(self):
        for extra in (
            b"\xff", b"def broken(", b"\x00", b'__name__="Again"',
            b'__version__ = get_version()', b'__icon__ = f"{42}"',
            b'__requirements__ = ["test", 3]', b'__author__ = b"bytes"',
            b'__license__ = "\\ud800"', b'__version__ = __app_version__ = "1"',
            b'__permissions__: list = []', b'__name__ += "x"',
        ):
            with self.subTest(extra=extra), self.assertRaises(MetadataError):
                parse_metadata(MINIMAL + extra)

    def test_size_limits(self):
        for extra in (
            b"#" * MAX_SOURCE_BYTES,
            b'__author__ = "' + b"a" * 1025 + b'"',
            ('__requirements__ = ' + repr(["a"*1024]*17)).encode(),
            ('__requirements__ = ' + repr(["a"]*33)).encode(),
        ):
            with self.subTest(length=len(extra)), self.assertRaises(MetadataError):
                parse_metadata(MINIMAL + extra)

    def test_category_filter_and_shape(self):
        for value, expected in (
            ('"media"', ["media"]), ('["tools","unknown","fun"]', ["tools", "fun"]),
        ):
            data = parse_metadata(MINIMAL + f"__category__={value}".encode())
            self.assertEqual(data["__category__"], expected)
        with self.assertRaises(MetadataError):
            parse_metadata(MINIMAL + b'__category__=["fun","media","tools","privacy"]')

    def test_requirements_and_permissions(self):
        source = MINIMAL + b'''__requirements__ = ["requests[socks]>=2; python_version >= '3.11'"]
__permissions__ = ["messages.send"]
'''
        self.assertEqual(parse_metadata(source)["__permissions__"], ["messages.send"])
        for extra in (b'__requirements__=["bad???"]', b'__permissions__=["unknown"]'):
            with self.subTest(extra=extra), self.assertRaises(MetadataError):
                parse_metadata(MINIMAL + extra)

    def test_legacy_and_explicit_target(self):
        data = parse_metadata(MINIMAL + b'__min_version__="11.12.0"')
        self.assertEqual(data["__app_version__"], ">=11.12.0")
        self.assertEqual(version_status(data), "unverified")
        explicit = parse_metadata(MINIMAL + b'__min_version__="11.12"\n__app_version__="<12"')
        self.assertEqual(explicit["__app_version__"], "<12")
        for app, sdk, expected in (
            (">=0.1.0.dev0,<0.2", "==0.1.*", "in-range"),
            (">=0.1.0", ">=0.1.0.dev0", "out-of-range"),
            ("<1", ">=1.4.4.3", "out-of-range"),
        ):
            with self.subTest(app=app, sdk=sdk):
                data = parse_metadata(MINIMAL + (
                    f'__platform__="lunagram"\n__app_version__={app!r}\n__sdk_version__={sdk!r}'
                ).encode())
                self.assertEqual(version_status(data), expected)

    def test_invalid_version_fields_and_platform(self):
        for extra in (
            b'__version__="alpha.beta"', b'__min_version__=">10"', b'__app_version__=">"',
            b'__sdk_version__=""', b'__platform__="unknown"',
        ):
            with self.subTest(extra=extra), self.assertRaises(MetadataError):
                parse_metadata(MINIMAL + extra)

    def test_resource_metadata_is_inert(self):
        extra = {
            "__cover__": "../cover.webp", "__website__": "https://example.org",
            "__icon__": "exteraPlugins/1", "__repository__": "https://example.org/repo",
            "__license__": "MIT", "__description__": "**Demo**", "__author__": "@demo",
        }
        data = parse_metadata(MINIMAL + "\n".join(f"{k}={v!r}" for k,v in extra.items()).encode())
        self.assertEqual({k: data[k] for k in extra}, extra)
