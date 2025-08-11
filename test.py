# test_api_pytest.py
import pytest
import requests
import json

BASE_URL = "http://localhost:3000"

@pytest.fixture
def base_url():
    return BASE_URL

def assert_header_contains(resp, header, contains):
    val = resp.headers.get(header, "")
    assert contains in val, f"header {header} no contiene {contains}. Valor: {val}"

def test_root_get(base_url):
    resp = requests.get(f"{base_url}/")
    assert resp.status_code == 200
    assert "Servidor listo" in resp.text

def test_usuarios_get_json(base_url):
    resp = requests.get(f"{base_url}/usuarios")
    assert resp.status_code == 200
    assert_header_contains(resp, "Content-Type", "application/json")
    data = json.loads(resp.text)
    assert isinstance(data, list)
    assert all(isinstance(x, dict) for x in data)

def test_usuarios_post_echo_len(base_url):
    payload = {"nombre": "Ada"}
    resp = requests.post(f"{base_url}/usuarios", json=payload)
    assert resp.status_code == 201
    assert "Recibido POST de longitud" in resp.text

def test_usuarios_put(base_url):
    resp = requests.put(f"{base_url}/usuarios")
    assert resp.status_code == 200
    assert "PUT usuarios" in resp.text

def test_usuarios_patch(base_url):
    resp = requests.patch(f"{base_url}/usuarios")
    assert resp.status_code == 200
    assert "PATCH usuarios" in resp.text

def test_usuarios_delete(base_url):
    resp = requests.delete(f"{base_url}/usuarios")
    assert resp.status_code == 200
    assert "DELETE usuarios" in resp.text

@pytest.mark.parametrize("method", ["GET", "POST", "PUT", "PATCH", "DELETE", "OPTIONS"])
def test_ping_all_varios_metodos(base_url, method):
    resp = requests.request(method, f"{base_url}/ping")
    assert resp.status_code == 200
    assert "Pong" in resp.text

def test_404(base_url):
    resp = requests.get(f"{base_url}/no-existe")
    assert resp.status_code == 404
    assert "No hay ruta" in resp.text or "Ruta no encontrada" in resp.text

def test_405_allow(base_url):
    resp = requests.post(f"{base_url}/")
    assert resp.status_code == 405
    allow = resp.headers.get("Allow", "")
    assert "GET" in allow
