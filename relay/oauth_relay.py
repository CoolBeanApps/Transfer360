#!/usr/bin/env python3
"""Small public HTTPS callback service for Transfer360 Google Drive sign-in.

Run behind an HTTPS reverse proxy. This service only holds OAuth tokens for a
short pending session; Drive listing and file content never pass through it.
"""
import argparse
import hmac
import http.server
import json
import os
import secrets
import threading
import time
import urllib.error
import urllib.parse
import urllib.request

SCOPE = 'https://www.googleapis.com/auth/drive.readonly'
TOKEN_URL = 'https://oauth2.googleapis.com/token'


def exchange(params):
    request = urllib.request.Request(TOKEN_URL,
        data=urllib.parse.urlencode(params).encode('ascii'),
        headers={'Content-Type': 'application/x-www-form-urlencoded'})
    try:
        with urllib.request.urlopen(request, timeout=20) as response:
            return json.load(response)
    except (urllib.error.HTTPError, urllib.error.URLError, TimeoutError):
        raise ValueError('Google refused the authorization or token refresh') from None


class Relay(http.server.ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = True

    def __init__(self, address, client_id, client_secret, redirect_uri):
        super().__init__(address, Handler)
        self.client_id, self.client_secret, self.redirect_uri = client_id, client_secret, redirect_uri
        self.sessions = {}
        self.lock = threading.Lock()
        self.last_created = []

    def prune(self):
        now = time.time()
        self.sessions = {k: v for k, v in self.sessions.items() if v['expires'] > now}
        self.last_created = [t for t in self.last_created if t > now-60]


class Handler(http.server.BaseHTTPRequestHandler):
    server_version = 'Transfer360 OAuth relay'

    def log_message(self, *args):
        # Never write OAuth codes, session IDs, refresh tokens or URL query strings.
        pass

    def respond(self, status, body, content_type='application/json'):
        if isinstance(body, (dict, list)):
            body = json.dumps(body).encode()
        elif isinstance(body, str):
            body = body.encode()
        self.send_response(status)
        self.send_header('Content-Type', content_type)
        self.send_header('Content-Length', str(len(body)))
        self.send_header('Cache-Control', 'no-store')
        self.send_header('Referrer-Policy', 'no-referrer')
        self.send_header('X-Content-Type-Options', 'nosniff')
        self.send_header('Content-Security-Policy', "default-src 'none'; style-src 'unsafe-inline'; frame-ancestors 'none'")
        self.end_headers()
        self.wfile.write(body)

    def do_POST(self):
        try:
            size = int(self.headers.get('Content-Length', 0))
            if size < 0 or size > 4096:
                return self.respond(413, {'error': 'Request too large'})
            obj = json.loads(self.rfile.read(size) or b'{}')
            if self.path == '/api/session':
                with self.server.lock:
                    self.server.prune()
                    if len(self.server.last_created) >= 60:
                        return self.respond(429, {'error': 'Try again shortly'})
                    self.server.last_created.append(time.time())
                    ident, secret, state = secrets.token_urlsafe(24), secrets.token_urlsafe(32), secrets.token_urlsafe(32)
                    self.server.sessions[ident] = dict(secret=secret, state=state, expires=time.time()+600,
                                                       status='pending', tokens=None)
                params = dict(client_id=self.server.client_id, redirect_uri=self.server.redirect_uri,
                              response_type='code', scope=SCOPE, access_type='offline', prompt='consent', state=state)
                url = 'https://accounts.google.com/o/oauth2/v2/auth?' + urllib.parse.urlencode(params)
                return self.respond(200, {'id': ident, 'secret': secret, 'authorize_url': url})
            if self.path == '/api/refresh':
                token = obj.get('refresh_token', '')
                if not isinstance(token, str) or not 10 <= len(token) <= 4096:
                    return self.respond(400, {'error': 'Invalid refresh token'})
                result = exchange(dict(client_id=self.server.client_id, client_secret=self.server.client_secret,
                                       refresh_token=token, grant_type='refresh_token'))
                return self.respond(200, {'access_token': result['access_token'], 'expires_in': result.get('expires_in', 3600)})
            self.respond(404, {'error': 'Unknown endpoint'})
        except (ValueError, KeyError):
            self.respond(400, {'error': 'Authorization failed'})

    def do_GET(self):
        path = urllib.parse.urlsplit(self.path)
        if path.path == '/health':
            return self.respond(200, {'app': 'Transfer360 OAuth callback'})
        if path.path == '/oauth/callback':
            args = urllib.parse.parse_qs(path.query)
            state = args.get('state', [''])[0]
            with self.server.lock:
                self.server.prune()
                match = next((s for s in self.server.sessions.values()
                    if hmac.compare_digest(s['state'], state) and s['status'] == 'pending'), None)
                if match:
                    match['status'] = 'exchanging'
            if not match:
                return self.respond(400, 'This sign-in session has expired.', 'text/plain; charset=utf-8')
            code = args.get('code', [''])[0]
            if not code or 'error' in args:
                match['status'] = 'error'
                return self.respond(400, 'Google access was not approved. Return to Transfer360 and try again.', 'text/plain; charset=utf-8')
            try:
                tokens = exchange(dict(code=code, client_id=self.server.client_id,
                    client_secret=self.server.client_secret, redirect_uri=self.server.redirect_uri,
                    grant_type='authorization_code'))
                if not tokens.get('refresh_token') or not tokens.get('access_token'):
                    raise ValueError('Missing tokens')
                with self.server.lock:
                    match['tokens'] = {'access_token': tokens['access_token'],
                                       'refresh_token': tokens['refresh_token'], 'expires_in': tokens.get('expires_in', 3600)}
                    match['status'] = 'ready'
                return self.respond(200, '<h1>Google Drive connected</h1><p>Return to your Xbox. This tab can be closed.</p>',
                                    'text/html; charset=utf-8')
            except (ValueError, KeyError):
                match['status'] = 'error'
                return self.respond(400, 'Could not finish Google sign-in. Return to Transfer360 and try again.', 'text/plain; charset=utf-8')
        if path.path.startswith('/api/session/'):
            ident = path.path.rsplit('/', 1)[-1]
            supplied = self.headers.get('Authorization', '').removeprefix('Bearer ')
            with self.server.lock:
                self.server.prune()
                item = self.server.sessions.get(ident)
                if not item or not hmac.compare_digest(item['secret'], supplied):
                    return self.respond(404, {'error': 'Session unavailable'})
                if item['status'] == 'ready':
                    tokens = item['tokens']
                    del self.server.sessions[ident]
                    return self.respond(200, tokens)
                if item['status'] == 'error':
                    return self.respond(400, {'error': 'Authorization failed'})
            return self.respond(202, {'status': 'pending'})
        self.respond(404, {'error': 'Unknown endpoint'})


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--bind', default='127.0.0.1')
    p.add_argument('--port', type=int, default=8110)
    args = p.parse_args()
    client_id = os.environ.get('GOOGLE_CLIENT_ID', '')
    secret = os.environ.get('GOOGLE_CLIENT_SECRET', '')
    redirect = os.environ.get('GOOGLE_REDIRECT_URI', '')
    if not client_id or not secret or not redirect.startswith('https://') or not redirect.endswith('/oauth/callback'):
        p.error('Set GOOGLE_CLIENT_ID, GOOGLE_CLIENT_SECRET and HTTPS GOOGLE_REDIRECT_URI ending /oauth/callback')
    server = Relay((args.bind, args.port), client_id, secret, redirect)
    print('Transfer360 OAuth callback listening on %s:%d behind HTTPS proxy' % (args.bind, args.port), flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


if __name__ == '__main__':
    main()
