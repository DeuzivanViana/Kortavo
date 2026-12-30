package io.github.deuzivanviana.kortavo.apk

import io.nativeforge.core.export.signing.Keystores
import java.io.ByteArrayOutputStream
import java.util.Base64
import kotlin.test.Test
import kotlin.test.assertContains
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith
import kotlin.test.assertNull

class SigningKeysTest {
    private val key = SigningKeys.temporary()
    private val secrets = mapOf(
        SigningKeys.KEYSTORE to ByteArrayOutputStream()
            .also { Keystores.writePkcs12(it, key, "kortavo", "secret".toCharArray()) }
            .let { Base64.getEncoder().encodeToString(it.toByteArray()) },
        SigningKeys.KEYSTORE_PASSWORD to "secret",
        SigningKeys.ALIAS to "kortavo",
    )

    @Test
    fun `reads the key from the secrets`() = assertEquals(key.sha256Fingerprint, SigningKeys.from(secrets)?.sha256Fingerprint)

    @Test
    fun `forgives line breaks in a pasted keystore`() {
        val pasted = secrets + (SigningKeys.KEYSTORE to secrets.getValue(SigningKeys.KEYSTORE).chunked(76).joinToString("\r\n", postfix = "\n"))
        assertEquals(key.sha256Fingerprint, SigningKeys.from(pasted)?.sha256Fingerprint)
    }

    @Test
    fun `has no key without a keystore, which GitHub gives as an empty text`() {
        assertNull(SigningKeys.from(emptyMap()))
        assertNull(SigningKeys.from(mapOf(SigningKeys.KEYSTORE to "", SigningKeys.ALIAS to "")))
    }

    @Test
    fun `says which secret is missing`() {
        val error = assertFailsWith<IllegalArgumentException> { SigningKeys.from(secrets - SigningKeys.ALIAS) }
        assertContains(error.message.orEmpty(), SigningKeys.ALIAS)
    }
}
