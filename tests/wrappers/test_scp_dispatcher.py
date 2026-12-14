import multiprocessing
import subprocess
import sys
import time
import unittest

if sys.platform != "win32" and multiprocessing.get_start_method(True) is None:
    multiprocessing.set_start_method("fork")

import odil


def run_server(use_abort):
    called = [False]

    def echo_callback(message):
        called[0] = True
        return 0

    association = odil.Association()
    association.set_tcp_timeout(5)
    association.receive_association("v4", 11113)

    echo_scp = odil.EchoSCP(association)
    echo_scp.set_callback(echo_callback)

    dispatcher = odil.SCPDispatcher(association)
    dispatcher.set_echo_scp(echo_scp)

    dispatcher.dispatch()

    termination_ok = False

    try:
        association.receive_message()
    except odil.AssociationReleased:
        termination_ok = True

    if called[0] and termination_ok:
        sys.exit(0)
    else:
        sys.exit(1)


class TestSCPDispatcher(unittest.TestCase):
    def test_echo(self):
        process = multiprocessing.Process(target=run_server, args=(False,))
        process.start()
        time.sleep(1.5)
        client_code = self.run_client()
        process.join(5)
        server_code = process.exitcode

        self.assertEqual(client_code, 0)
        self.assertEqual(server_code, 0)

    def run_client(self):
        command = ["echoscu", "-q"]
        command.extend(["localhost", "11113"])

        return subprocess.call(command)


if __name__ == "__main__":
    unittest.main()
